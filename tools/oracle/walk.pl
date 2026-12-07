# Fährt einen stehenden Orakel-Lauf (docs/slice.md) und protokolliert dabei Lage und Gang des Helden und weiterer
# Kreaturen aus dem Speicher von Sacred.exe. Eingaben und Proben laufen in einem Prozess, haben also dieselbe Uhr.
#   docker exec --privileged -u 0 -e DISPLAY=:1 sg-oracle perl /out/walk.pl /out/<befehle>.txt /out/<protokoll>.txt
# Befehle, einer je Zeile (# Kommentar):
#   list <radius>      Kreaturen bis radius Welteinheiten um den Helden ins Protokoll schreiben
#   watch <id> ...     diese Kennungen zusätzlich zum Helden (1) protokollieren
#   watchtype <typ>    alle Objekte dieses Typs zusätzlich protokollieren
#   sample <s>         s Sekunden lang proben
#   move <x> <y> | down | up | click <x> <y> | rclick <x> <y> | keydown <taste> | keyup <taste>
#   shot <name> | mark <text>
# Protokoll: "<ms> <id> p=x,y f=Stockwerk l=Lage a=Aktion/Unterzustand g=Gangart s=Platz der Bewegung
# t=Ziel w=Index/Ende v=Tempo m=gerader Modus (+0x164)/+0x175 fr=Bildzähler cam=x,y", nur wenn sich etwas außer fr geändert hat, dazu "way" mit den
# Wegpunkten, wenn sie sich ändern. Felder der Kreatur nach OpenSacred docs/re/movement.md (nur gelesen).
use strict;
use warnings;
my ($cmds, $out) = @ARGV;
die "Aufruf: walk.pl befehle protokoll\n" unless $out;

sub now_ms {
    my $tv = "\0" x 16;
    syscall(96, $tv, 0);    # gettimeofday (x86_64)
    my ($s, $u) = unpack 'q q', $tv;
    return $s * 1000 + int($u / 1000);
}

my ($pid, $mem);
for my $dir (glob '/proc/[0-9]*') {
    open my $c, '<', "$dir/cmdline" or next;
    local $/;
    my $cl = <$c> // '';
    next unless $cl =~ /Sacred\.exe/i;
    my ($p) = $dir =~ /(\d+)$/;
    open my $m, '<:raw', "$dir/mem" or next;
    sysseek($m, 0xAD5C40, 0) or next;
    my $b = '';
    next unless sysread($m, $b, 4) == 4 && unpack('V', $b);
    ($pid, $mem) = ($p, $m);
    last;
}
die "Sacred.exe nicht gefunden\n" unless $pid;

sub rd {
    my ($addr, $len) = @_;
    my $b = '';
    sysseek($mem, $addr, 0) or return undef;
    return sysread($mem, $b, $len) == $len ? $b : undef;
}
sub u32 { my $b = rd($_[0], 4); return defined $b ? unpack('V', $b) : 0 }

# Weltansicht über ihre vtable (0x8920F8, docs/slice.md "Speicher lesen").
my $view = 0;
{
    open my $maps, '<', "/proc/$pid/maps" or die "maps: $!";
    my $needle = pack 'V', 0x8920F8;
    for (<$maps>) {
        my ($s, $e, $p) = /^([0-9a-f]+)-([0-9a-f]+) (\S+)/ or next;
        next unless $p =~ /^rw/;
        ($s, $e) = (hex $s, hex $e);
        next if $s >= 0x80000000 || $e - $s > 0x10000000;
        my $buf = rd($s, $e - $s) // next;
        my $at = index($buf, $needle);
        next if $at < 0;
        $view = $s + $at;
        last;
    }
}

sub object {    # Zeiger des Objekts einer Kennung (0x5FE000, Objektverwalter bei [0xAD5C40])
    my ($id) = @_;
    my $om = u32(0xAD5C40);
    my ($b, $e) = (u32($om + 4), u32($om + 8));
    return 0 if $id >= ($e - $b) / 4;
    return u32($b + 4 * $id);
}
sub count_objects {
    my $om = u32(0xAD5C40);
    return (u32($om + 8) - u32($om + 4)) / 4;
}

# Zelle des Bodens (0x634C50, Ebene 0): Welt bei [0xAD3560], Sektornummern ab +0x284 (128 je Zeile), Sektoren ab
# +0x240, je Sektor die erste Zelle ab +0x44 und die Zellen (32 Byte) ab +0x6C. Gibt Flags (+0x1E) und Boden (+0x1F).
sub cell {
    my ($cx, $cy) = @_;
    my $w = u32(0xAD3560) or return;
    my $n = unpack 'v', (rd($w + 0x284 + 2 * (int($cy / 64) * 128 + int($cx / 64)), 2) // return);
    my $s = u32(u32($w + 0x240) + 4 * $n) or return;
    my $cells = u32($s + 0x6C) or return;
    my ($ox, $oy) = (u32($s + 0x44), u32($s + 0x48));
    my $b = rd($cells + 32 * (($cy - $oy) * 64 + ($cx - $ox)), 32) // return;
    return (unpack('x30 C', $b), unpack('x31 C', $b));
}

my @watch = (1);
my %types;
my (%last, %lastway);
open my $log, '>>', $out or die "$out: $!";
{ my $old = select $log; $| = 1; select $old; }
print $log sprintf("# %d pid %d view %08x objects %d\n", now_ms(), $pid, $view, count_objects());

sub state_of {
    my ($id) = @_;
    my $o = object($id) or return;
    my $b = rd($o, 0x3A8) // return;
    my ($x, $y) = unpack 'x28 l< l<', $b;
    my $f = unpack 'x36 C', $b;
    my $l = unpack 'x44 V', $b;
    my $slot = unpack 'x100 V', $b;
    my $action = unpack 'x336 v', $b;      # +0x150
    my $sub = unpack 'x338 v', $b;         # +0x152
    my ($tx, $ty) = unpack 'x344 l< l<', $b;    # +0x158, +0x15C
    my $gait = unpack 'x504 V', $b;        # +0x1F8
    my $idx = unpack 'x877 V', $b;         # +0x36D
    my $end = unpack 'x881 V', $b;         # +0x371
    my $speed = unpack 'x885 V', $b;       # +0x375
    my @way = unpack 'x749 l<26', $b;      # +0x2ED: 13 Punkte
    my $mode = sprintf '%d/%d', unpack('x356 C', $b), unpack('x373 C', $b);    # +0x164 gerade, +0x175
    return ($x, $y, $f, $l, $action, $sub, $gait, $slot, $tx, $ty, $idx, $end, $speed, \@way, $mode);
}

sub probe {
    my $cam = $view ? sprintf('%d,%d', unpack('l< l<', rd($view + 0x14, 8) // "\0" x 8)) : '-';
    my $frame = u32(0xCD7A50);
    my $t = now_ms();
    for my $id (@watch) {
        my @s = state_of($id) or next;
        my ($x, $y, $f, $l, $a, $sub, $g, $slot, $tx, $ty, $idx, $end, $v, $way, $mode) = @s;
        my $line = "p=$x,$y f=$f l=$l a=$a/$sub g=$g s=$slot t=$tx,$ty w=$idx/$end v=$v m=$mode";
        $line .= " cam=$cam" if $id == 1;
        if (!defined $last{$id} || $last{$id} ne $line) {
            print $log "$t $id $line fr=$frame\n";
            $last{$id} = $line;
        }
        my $n = $end < 13 ? $end : 12;
        my $ws = join ' ', map { "$way->[2*$_],$way->[2*$_+1]" } 0 .. $n;
        if (!defined $lastway{$id} || $lastway{$id} ne $ws) {
            print $log "$t $id way $ws\n" if $end > 0;
            $lastway{$id} = $ws;
        }
    }
}

sub sample {
    my ($secs) = @_;
    my $until = now_ms() + $secs * 1000;
    do {
        probe();
        select undef, undef, undef, 0.012;
    } while (now_ms() < $until);
}

sub xdo { system('xdotool', @_) == 0 or print $log "# xdotool @_ fehlgeschlagen\n" }
sub mark { print $log now_ms(), " # @_\n" }

sub list {
    my ($radius) = @_;
    my @h = state_of(1) or return;
    my $n = count_objects();
    for my $id (1 .. $n - 1) {
        my $o = object($id) or next;
        my $b = rd($o, 0x40) // next;
        my $type = unpack 'x16 V', $b;
        my ($x, $y) = unpack 'x28 l< l<', $b;
        next if abs($x - $h[0]) > $radius || abs($y - $h[1]) > $radius;
        my $f = unpack 'x36 C', $b;
        print $log now_ms(), " # object id=$id type=$type p=$x,$y f=$f\n";
    }
}

open my $in, '<', $cmds or die "$cmds: $!";
while (my $line = <$in>) {
    $line =~ s/\r?\n$//;
    next if $line =~ /^\s*(#|$)/;
    my ($c, @a) = split ' ', $line;
    if ($c eq 'list') { list($a[0]) }
    elsif ($c eq 'watch') { @watch = (1, @a) }
    elsif ($c eq 'watchtype') {
        for my $id (2 .. count_objects() - 1) {
            my $o = object($id) or next;
            push @watch, $id if u32($o + 0x10) == $a[0];
        }
        mark("watch @watch");
    }
    elsif ($c eq 'sample') { sample($a[0]) }
    elsif ($c eq 'move') { xdo('mousemove', @a); mark("move @a") }
    elsif ($c eq 'down') { xdo('mousedown', 1); mark('down') }
    elsif ($c eq 'up') { xdo('mouseup', 1); mark('up') }
    elsif ($c eq 'click' || $c eq 'rclick') {
        xdo('mousemove', @a);
        sample(0.1);
        my $b = $c eq 'click' ? 1 : 3;
        mark("$c @a");
        xdo('mousedown', $b);
        sample(0.08);
        xdo('mouseup', $b);
    }
    elsif ($c eq 'keydown' || $c eq 'keyup') { xdo($c, @a); mark("$c @a") }
    elsif ($c eq 'shot') { mark("shot $a[0]"); system('import', '-window', 'root', "/out/$a[0].png") }
    elsif ($c eq 'mark') { mark("@a") }
    elsif ($c eq 'frame') { mark('frame ' . u32(0xCD7A50)) }
    elsif ($c eq 'cells') {    # cells x0 y0 x1 y1: je Zelle Flags:Boden, hexadezimal
        for my $cy ($a[1] .. $a[3]) {
            mark("cells $cy " . join ' ', map { my @v = cell($_, $cy); @v ? sprintf('%02x:%02x', @v) : '-' } $a[0] .. $a[2]);
        }
    }
    else { mark("unbekannt: $line") }
}
mark('ende');
