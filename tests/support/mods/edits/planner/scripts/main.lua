local games = 0

assert(not pcall(lom.edit, "ANA/MAPINFO/A.IMG", 0, 1, 1), "planned an edit outside game_start")

lom.on("game_start", function()
    games = games + 1
    assert(not pcall(lom.edit, "../A.IMG", 0, 1, 1), "edited outside the disc")
    assert(not pcall(lom.edit, "ANA/MAPINFO/A.IMG", 0, 3, 1), "edited 3 bytes as a number")
    assert(not pcall(lom.edit, "ANA/MAPINFO/A.IMG", 0, 1, 256), "put 256 in a byte")
    assert(not pcall(lom.edit, "ANA/MAPINFO/A.IMG", -1, 1, 1), "edited before the start")
    assert(not pcall(lom.edit, "ANA/MAPINFO/A.IMG", 0, ""), "edited nothing")

    if games == 1 then
        lom.edit("ANA/MAPINFO/A.IMG", 2, 2, 0xBEEF)
        lom.edit("ana/mapinfo/a.img", 5, "XY")
        lom.edit("ANA/MAPINFO/A.IMG", 6, 1, -1)
    end
end)
