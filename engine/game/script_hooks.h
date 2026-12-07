#pragma once
// Erweiterungspunkt des Skript-Hosts (Paket interact, docs/module-interact.md): GameScriptHost reicht Dialog-,
// Auslöser-, Behälter- und Questbefehle an einen angehängten Empfänger weiter, bevor er sie selbst zählt. So
// bleibt engine/game ohne Abhängigkeit von engine/interact; ohne Empfänger verhält sich der Host wie bisher.
// Alle Methoden haben eine leere Vorgabe. Ohne Windows-Header.
#include <cstdint>
#include <string>

#include "script/interpreter.h"

namespace sacred::game {

class ScriptHooks {
public:
    virtual ~ScriptHooks() = default;

    // Text (26): Schlüssel 1E, append mit Marke 7C (fügt an statt zu ersetzen).
    virtual void hook_dialog_text(const std::string& key, bool append, const script::CallContext& ctx) {
        (void)key, (void)append, (void)ctx;
    }
    // SetButton (60): erstes 01 Beschriftung, zweites 01 Funktion.
    virtual void hook_dialog_button(const std::string& label, const std::string& function,
                                    const script::CallContext& ctx) {
        (void)label, (void)function, (void)ctx;
    }
    // Popup (95): Dialog nach Namen für den Helden selbst.
    virtual void hook_open_dialog(const std::string& name, const script::CallContext& ctx) { (void)name, (void)ctx; }
    // DelDlg (44): die Kreatur des Zusammenhangs verliert ihren Dialog.
    virtual void hook_remove_dialog(const script::CallContext& ctx) { (void)ctx; }
    // PlaySound (104).
    virtual void hook_play_sound(const std::string& name, const script::CallContext& ctx) { (void)name, (void)ctx; }
    // QuestBook (53) und Questereignisse.
    virtual void hook_quest_log(int32_t quest, int32_t kind, const std::string& text_key) {
        (void)quest, (void)kind, (void)text_key;
    }
    virtual void hook_quest_event(int32_t quest, script::QuestEvent ev) { (void)quest, (void)ev; }
    // CreateObj hat ein Objekt in die Welt gelegt (ohne 61/62 oder mit 8E): Name 01, Funktion 41, 8E.
    virtual void hook_object_placed(uint32_t object, const std::string& name, const std::string& function,
                                    bool quest_item) {
        (void)object, (void)name, (void)function, (void)quest_item;
    }
    // DelNPC/DelOBJ nach Namen.
    virtual void hook_remove_object(const std::string& name) { (void)name; }
    // Übrige Weltdatensätze; true, wenn der Empfänger den Datensatz mit Wirkung umgesetzt hat.
    virtual bool hook_world_record(const script::Record& r, const script::CallContext& ctx) {
        (void)r, (void)ctx;
        return false;
    }
    // Bedingungs-Tags: -1 nicht zuständig, 0 falsch, 1 wahr.
    virtual int hook_condition(const script::Operand& op, const script::CallContext& ctx) {
        (void)op, (void)ctx;
        return -1;
    }
};

}  // namespace sacred::game
