Tracker:AddItems("items/items.json")
Tracker:AddMaps("maps/maps.json")
Tracker:AddLayouts("layouts/tracker.json")
Tracker:AddLocations("locations/areas.json")

if PopVersion and PopVersion >= "0.18.0" then
    ScriptHost:LoadScript("scripts/autotracking/archipelago.lua")
end
