ScriptHost:LoadScript("scripts/autotracking/item_mapping.lua")
ScriptHost:LoadScript("scripts/autotracking/location_mapping.lua")

CUR_INDEX = -1
PROGRESSIVE_DASH_COUNT = 0
CHECKED_LOCATIONS = {}

function onClear(slot_data)
    CUR_INDEX = -1
    PROGRESSIVE_DASH_COUNT = 0
    CHECKED_LOCATIONS = {}
    for _, v in pairs(ITEM_MAPPING) do
        if v[1] ~= "progressive_dash" then
            local obj = Tracker:FindObjectForCode(v[1])
            if obj then
                if v[2] == "toggle" then
                    obj.Active = false
                elseif v[2] == "consumable" then
                    obj.AcquiredCount = 0
                end
            end
        end
    end
    for _, loc_path in pairs(LOCATION_MAPPING) do
        local obj = Tracker:FindObjectForCode(loc_path)
        if obj then
            obj.AvailableChestCount = obj.ChestCount
        end
    end
end

function onItem(index, item_id, item_name, player_number)
    if index <= CUR_INDEX then
        return
    end
    CUR_INDEX = index
    local v = ITEM_MAPPING[item_id]
    if not v then
        return
    end
    if v[1] == "progressive_dash" then
        PROGRESSIVE_DASH_COUNT = PROGRESSIVE_DASH_COUNT + 1
        if PROGRESSIVE_DASH_COUNT == 1 then
            local d = Tracker:FindObjectForCode("dash")
            if d then d.Active = true end
        elseif PROGRESSIVE_DASH_COUNT >= 2 then
            local d = Tracker:FindObjectForCode("dash")
            local p = Tracker:FindObjectForCode("pierce")
            if d then d.Active = true end
            if p then p.Active = true end
        end
        return
    end
    local obj = Tracker:FindObjectForCode(v[1])
    if obj then
        if v[2] == "toggle" then
            obj.Active = true
        elseif v[2] == "consumable" then
            obj.AcquiredCount = obj.AcquiredCount + 1
        end
    end
end

function onLocation(location_id, location_name)
    if CHECKED_LOCATIONS[location_id] then
        return
    end
    CHECKED_LOCATIONS[location_id] = true
    local loc_path = LOCATION_MAPPING[location_id]
    if not loc_path then
        return
    end
    local obj = Tracker:FindObjectForCode(loc_path)
    if obj then
        obj.AvailableChestCount = math.max(0, obj.AvailableChestCount - 1)
    end
end

Archipelago:AddClearHandler("clear handler", onClear)
Archipelago:AddItemHandler("item handler", onItem)
Archipelago:AddLocationHandler("location handler", onLocation)
