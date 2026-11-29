assert(lom.option("doors") == "off" and lom.option("speed") == "slow")

local started

lom.on("game_start", function()
    started = lom.option("doors")
end)

lom.on("scene_enter", function(scene)
    if scene == 1 then
        lom.option("nope")
    end

    assert(lom.option("doors") == started, "the game's choice changed")
end)
