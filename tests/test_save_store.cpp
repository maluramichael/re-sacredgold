#include <windows.h>

#include <string>

#include "check.h"
#include "core/file.h"
#include "flow/save_store.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST(save_store_roundtrip) {
    char tmp[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, tmp);
    const std::string dir = path_join(std::string(tmp), "sacred_save_store_test");
    SaveStore st(dir);
    for (int i = 0; i < 100; ++i) st.remove(i);

    check(st.list().empty() && st.free_slot() == 1, "leerer Ordner: keine Spielstände, erster freier Platz 1");
    Image big(512, 384, 0xff102030u);
    SaveFileData a;
    a.slot = 0;
    a.name = "QUICKSAVE";
    a.time = 1765000000;
    a.picture = SaveStore::thumbnail(big);
    a.state = {1, 2, 3, 4, 5};
    check(a.picture.width == 128 && a.picture.height == 96 && a.picture.at(10, 10) == 0xff102030u,
          "Bild auf 128 x 96 verkleinert, Farbe bleibt");
    check(st.write(a), "Schnellspeicher geschrieben");
    SaveFileData b;
    b.slot = 3;
    b.name = "Zweiter Stand ä";
    b.time = 1765000100;
    check(st.write(b), "Platz 3 ohne Bild geschrieben");
    check(st.free_slot() == 1, "erster freier Platz bleibt 1");

    const std::vector<SaveFileData> list = st.list();
    check(list.size() == 2 && list[0].slot == 0 && list[1].slot == 3 && list[1].name == b.name &&
              list[0].picture.width == 128 && list[1].picture.empty(),
          "Liste: zwei Einträge nach Platz, Namen und Bilder");
    SaveFileData r;
    check(st.read(0, &r) && r.state == a.state && r.time == a.time && r.picture.pixels == a.picture.pixels,
          "Lesen gibt Zustand, Zeit und Bild zurück");

    // Abgeschnittene Datei: wird nicht gelistet, Lesen scheitert.
    {
        std::vector<uint8_t> d = read_file(path_join(dir, SaveStore::file_name(0)));
        d.resize(40);
        write_file(path_join(dir, SaveStore::file_name(5)), d);
    }
    check(st.list().size() == 2 && !st.read(5, &r), "abgeschnittene Datei wird übergangen");
    check(st.remove(0) && st.remove(3) && st.remove(5) && st.list().empty(), "Löschen entfernt die Dateien");
    RemoveDirectoryA(dir.c_str());
}
