#pragma once
// Ausgabe-Optionen von sacred.exe und Umschalten zur Laufzeit (gemeinsam für alle Prüfansichten).
//   -renderer d3d9|metal|gdi|auto  Vorgabe auto: Direct3D 9, auf macOS Metal, sonst Software (GDI, SDL)
//   -fullscreen               Vollbild beim Start (randlos in Desktopgröße)
//   -exclusive                Vollbild als echter exklusiver Modus (Größe aus -res)
//   -vsync 0|1                Vorgabe 1
// Alt+Enter schaltet zwischen Fenster und Vollbild um.
#include <memory>

#include "gfx/renderer.h"

namespace sacred {

struct Options;
class Window;

class DisplayControl {
public:
    explicit DisplayControl(const Options& opt);

    RendererKind kind() const { return kind_; }
    // Einstellungen für den Start (Fenster mit -res, oder Vollbild).
    const DisplaySettings& initial() const { return initial_; }

    // Legt den Renderer an (mit Rückfall auf GDI) und meldet ihn im Log.
    std::unique_ptr<Renderer> open(Window& window) const;

    // Alt+Enter abholen und umschalten. true, wenn umgeschaltet wurde.
    bool handle_toggle(Window& window, Renderer& r);
    // Fenster <-> Vollbild (randlos oder exklusiv, je nach -exclusive).
    void toggle(Renderer& r);
    // Neue Auflösung: im Fenster und randlos ein Fenster dieser Größe, im exklusiven Modus der Bildschirmmodus.
    void set_windowed_size(Renderer& r, int w, int h);

    // Erweiterung Paket ui (Optionsmenü, Einstellungsdatei):
    // Startwerte setzen (vor open), z. B. aus sacred.ini, wo die Kommandozeile nichts angibt (im
    // Hintergrundmodus immer Fenster). Exclusive
    // schaltet zugleich das exklusive Vollbild für Alt+Enter ein.
    void set_initial(const DisplaySettings& s);
    void set_kind(RendererKind k) { kind_ = k; }
    // Modus, Größe und VSync zur Laufzeit übernehmen (Optionsmenü, OK). false: der Renderer lehnt ab, die
    // alten Einstellungen gelten weiter.
    bool apply(Renderer& r, const DisplaySettings& s);

private:
    RendererKind kind_ = RendererKind::Auto;
    DisplaySettings initial_;
    DisplaySettings windowed_;  // letzte Fenstereinstellung, für die Rückkehr aus dem Vollbild
    bool exclusive_ = false;
};

}  // namespace sacred
