-- Beispiel für einen Lua-Mod (docs/module-mods.md, "Lua-API"). Er ändert nichts am Spiel, er zeigt nur den Weg:
-- Ereignisse anmelden, den Zufall der Engine nutzen, ins Log schreiben (sacred.log, Zeilen "Mod <Name>: ...").
-- Es gibt kein io, os, debug, require und kein math.random: Mods sind abgeschottet, ihr Zufall kommt aus der Engine.
-- dt ist die Bildzeit der Spiellogik (gemessen), dieser Mod hängt beim Zählen also von der Bildrate ab.

local frames = 0
local seconds = 0

engine.register_handler("on_game_start", function()
  engine.log("Das Spiel beginnt (api " .. engine.api .. "), Würfel: " .. engine.random(1, 6))
end)

engine.register_handler("on_frame", function(dt)
  frames = frames + 1
  seconds = seconds + dt
  if frames % 1000 == 0 then
    engine.log(string.format("%d Bilder in %.1f s, Würfel: %d", frames, seconds, engine.random(1, 6)))
  end
end)
