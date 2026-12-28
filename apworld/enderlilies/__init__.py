from typing import Any, Dict, List, Optional, TextIO, Tuple, Type, Union

from BaseClasses import Item, ItemClassification, Location, Region, Tutorial
from Fill import swap_location_item
from Options import Option
from worlds.AutoWorld import WebWorld, World
from worlds.generic.Rules import add_item_rule, set_rule

from .EntranceRandomizer import EntranceRandomizer
from .Items import ItemData, ItemGroup, items
from .Locations import LocationData, LocationGroup, locations
from .Names import names as el
from .Options import (
    AddUnusedItems,
    ChapterMax,
    ChapterMin,
    DashBeforeLance,
    EarlyManeuver,
    EnderLiliesGameOptions,
    EnemyRebalance,
    Goal,
    ItemPoolPriority,
    NewGamePlusAI,
    RandomizeEntrances,
    ShuffleBGM,
    ShuffleEnemies,
    ShuffleRelicsCosts,
    ShuffleSpiritsUpgrades,
    StartingLocation,
    StartingSpirit,
    StartingWeaponUsesAncientSouls,
    StoneTabletsPlacement,
    SubSpiritsIncreaseChapter,
)
from .Regions import entrances, indirect_connections, regions as regions_list
from .Rules import get_rules

ENDERLILIES = "Ender Lilies"
WORLD_VERSION = "1.1.1"


class EnderLiliesWeb(WebWorld):
    setup_en = Tutorial(
        "Multiworld Setup Tutorial",
        "A guide to setting up the Ender Lilies randomizer connected to an Archipelago Multiworld.",
        "English",
        "setup_en.md",
        "setup/en",
        ["Neocerber", "Lurch9229", "Ender Lilies Decrypted contributors"],
    )

    theme = "partyTime"
    tutorials = [setup_en]


class EnderLiliesEvent(Item):
    game = ENDERLILIES

    def key(self) -> str:
        return self.name


class EnderLiliesItem(Item):
    game = ENDERLILIES
    data: ItemData

    def __init__(self, name: str, data: ItemData, player: int):
        super().__init__(name, data.classification, data.code, player)
        self.data = data

    def key(self) -> str:
        return self.data.key


class EnderLiliesLocation(Location):
    game = ENDERLILIES
    data: LocationData

    def __init__(self, player: int, name: str, data: LocationData, parent: Optional[Region] = None):
        super().__init__(player, name, data.address, parent)
        self.data = data

    def key(self) -> str:
        return self.data.key


class EnderLiliesWorld(World):
    """
    Ender Lilies: QUIETUS OF THE KNIGHTS
    """

    game = ENDERLILIES
    web = EnderLiliesWeb()
    options_dataclass = EnderLiliesGameOptions
    options: EnderLiliesGameOptions
    location_name_to_id = {name: data.address for name, data in locations.items() if data.address is not None}
    item_name_to_id = {name: data.code for name, data in items.items() if data.code is not None}
    item_name_groups = {
        item_group.name: {name for name, data in items.items() if data.item_group == item_group}
        for item_group in ItemGroup
    }
    location_name_groups = {
        location_group.name: {name for name, data in locations.items() if data.location_group == location_group}
        for location_group in LocationGroup
    }

    def __init__(self, multiworld, player: int):
        super().__init__(multiworld, player)
        self.randomized_entrances: Dict[str, str] = {}

    def generate_early(self) -> None:
        if self.options.start_chapter.value > self.options.max_chapter.value:
            self.options.max_chapter.value = self.options.start_chapter.value

        early_maneuver_opt = self.options.early_maneuver
        if early_maneuver_opt.value != EarlyManeuver.option_none:
            maneuver_items = early_maneuver_opt.get_early_maneuver(self.options.starting_location.value)
            if self.options.dash_before_lance:
                maneuver_items = [
                    "Progressive Dash" if item == "Dash" else item for item in maneuver_items
                ]
            if early_maneuver_opt.value == EarlyManeuver.option_local:
                non_local_items = self.options.non_local_items.value
                avail_local_maneuver = [item for item in maneuver_items if item not in non_local_items]
                if avail_local_maneuver:
                    item_name = self.random.choice(avail_local_maneuver)
                    self.multiworld.local_early_items[self.player][item_name] = 1
            elif early_maneuver_opt.value == EarlyManeuver.option_global and maneuver_items:
                item_name = self.random.choice(maneuver_items)
                self.multiworld.early_items[self.player][item_name] = 1

    def create_item(self, item: str) -> Item:
        if item in self.item_name_to_id:
            return EnderLiliesItem(item, items[item], self.player)
        return EnderLiliesEvent(item, ItemClassification.progression, None, self.player)

    def create_items(self) -> None:
        starting_items = self.assign_starting_items()
        use_progressive_dash = bool(self.options.dash_before_lance.value)

        pool: List[Item] = []
        for item_name, data in items.items():
            if item_name in starting_items:
                continue
            if data.unused and not self.options.add_unused_items.value:
                continue
            if item_name == "Progressive Dash":
                if use_progressive_dash:
                    pool.append(self.create_item("Progressive Dash"))
                    pool.append(self.create_item("Progressive Dash"))
                continue
            if use_progressive_dash and item_name in ("Dash", "Piercing Spectral Lance"):
                continue
            for _ in range(data.count or 0):
                pool.append(self.create_item(item_name))

        unfilled_count = len(self.multiworld.get_unfilled_locations(self.player))
        self.random.shuffle(pool)
        pool = self.options.item_pool_priority.sort_items_list(pool, unfilled_count)

        while len(pool) < unfilled_count:
            pool.append(self.create_filler())

        if self.options.stone_tablets_placement.value == StoneTabletsPlacement.option_region:
            self.options.local_items.value.add("Stone Tablet Fragment")
            for item in pool:
                if item.name == "Stone Tablet Fragment":
                    item.classification = ItemClassification.progression_skip_balancing

        self.multiworld.itempool.extend(pool)

    def create_regions(self) -> None:
        victory_locations: List[str] = self.options.goal.get_victory_locations()
        starting_location: str = self.options.starting_location.get_starting_location()

        self.randomized_entrances = {}
        if self.options.entrance_randomizer.value:
            er = EntranceRandomizer(starting_location)
            portals = er.get_portals()
            self.random.shuffle(portals)
            self.randomized_entrances = er.Randomize(portals)

        regions: Dict[str, Region] = {
            "Menu": Region("Menu", self.player, self.multiworld),
        }
        starting_spirit = EnderLiliesLocation(
            self.player, "Starting Spirit", locations["Starting Spirit"], regions["Menu"]
        )
        regions["Menu"].locations.append(starting_spirit)

        # 1 region per room
        for region_name in regions_list:
            regions[region_name] = Region(region_name, self.player, self.multiworld)

        # 1 region per room entrance
        for entrance, region_name in entrances.items():
            regions[entrance] = Region(entrance, self.player, self.multiworld)
            regions[entrance].connect(regions[region_name])

        rules, _ = get_rules(self.player)
        is_real_gen = not hasattr(self.multiworld, "generation_is_fake")
        for region_name, region_locations in regions_list.items():
            for location in region_locations:
                if is_real_gen and location == starting_location:
                    regions["Menu"].connect(regions[region_name])
                if locations[location].content and locations[location].content in entrances:
                    if not is_real_gen:
                        continue
                    destination_name = self.randomized_entrances.get(location, locations[location].content)
                    region_exit = regions[region_name].connect(
                        regions[destination_name], location, rules[location]
                    )
                    if location in indirect_connections:
                        for indirect_region in indirect_connections[location]:
                            self.multiworld.register_indirect_condition(regions[indirect_region], region_exit)
                else:
                    check = EnderLiliesLocation(self.player, location, locations[location], regions[region_name])
                    regions[region_name].locations.append(check)
                    if check.data.address:
                        continue
                    check.show_in_spoiler = False
                    if location in victory_locations:
                        check.place_locked_item(self.create_item("Victory"))
                    else:
                        check.place_locked_item(self.create_item(check.data.content))

        self.multiworld.regions.extend(regions.values())

    def interpret_slot_data(self, slot_data: Dict[str, Any]) -> None:
        from .StartingLocations import startingLocationsData

        starting_room = int(slot_data.get("SETTINGS:starting_room", 0))
        starting_location: str = el[startingLocationsData[starting_room].clientKey]
        regions: Dict[str, Region] = self.multiworld.regions.region_cache[self.player]
        self.randomized_entrances = {}
        for loc, data in locations.items():
            if data.key and data.key in slot_data and data.content in entrances:
                self.randomized_entrances[loc] = slot_data[data.key]

        rules, _ = get_rules(self.player)
        for region_name, region_locations in regions_list.items():
            for location in region_locations:
                if location == starting_location:
                    regions["Menu"].connect(regions[region_name])
                if locations[location].content and locations[location].content in entrances:
                    destination_name = self.randomized_entrances.get(location, locations[location].content)
                    region_exit = regions[region_name].connect(
                        regions[destination_name], location, rules[location]
                    )
                    if location in indirect_connections:
                        for indirect_region in indirect_connections[location]:
                            self.multiworld.register_indirect_condition(regions[indirect_region], region_exit)

        set_rule(self.multiworld.get_location(starting_location, self.player), lambda s: True)

    def post_fill(self) -> None:
        if self.options.stone_tablets_placement.value == StoneTabletsPlacement.option_region:
            tablets_locations: List[Location] = self.multiworld.find_item_locations(el["tablet"], self.player)
            if tablets_locations:
                tablet = tablets_locations[0].item
                valid_locations: List[Location] = [
                    location
                    for location in self.multiworld.get_locations(self.player)
                    if not location.locked
                    and location.can_fill(self.multiworld.state, tablet)
                    and (location.item is None or not location.item.advancement)
                ]
                self.random.shuffle(valid_locations)
                swaps: List[Tuple[Location, Location]] = StoneTabletsPlacement.place_tablets_in_regions(
                    tablets_locations, valid_locations
                )
                for src, dst in swaps:
                    swap_location_item(src, dst, True)
        return super().post_fill()

    def set_rules(self) -> None:
        locations_rules, items_rules = get_rules(self.player)

        for name, rule in locations_rules.items():
            if locations[name].content in entrances:
                continue
            location = self.multiworld.get_location(name, self.player)
            set_rule(location, rule)
        for name, rule in items_rules.items():
            add_item_rule(self.multiworld.get_location(name, self.player), rule)

        if not hasattr(self.multiworld, "generation_is_fake"):
            starting_location = self.options.starting_location.get_starting_location()
            set_rule(self.multiworld.get_location(starting_location, self.player), lambda s: True)

        self.multiworld.completion_condition[self.player] = lambda state: state.has("Victory", self.player)

    def fill_slot_data(self) -> Dict[str, Any]:
        slot_data: Dict[str, Any] = {}

        # Metadata & lookup tables for the native mod client
        slot_data["AP.world_version"] = WORLD_VERSION
        slot_data["AP.goal"] = self.options.goal.current_key
        slot_data["AP.victory"] = self.options.goal.get_victory_locations()
        slot_data["AP.key_to_address"] = {
            data.key: data.address for _, data in locations.items() if data.address and data.key
        }
        slot_data["AP.key_to_code"] = {
            data.key: data.code for _, data in items.items() if data.code and data.key
        }

        slot_data["SEED"] = str(self.multiworld.seed)

        if self.options.balance_enemies.value:
            slot_data[f"SETTINGS:{EnemyRebalance.name}"] = None
        if self.options.shuffle_slots.value:
            slot_data[f"SETTINGS:{ShuffleRelicsCosts.name}"] = None
        if self.options.shuffle_enemies.value:
            slot_data[f"SETTINGS:{ShuffleEnemies.name}"] = None
        if self.options.minibosses_chapter.value:
            slot_data[f"SETTINGS:{SubSpiritsIncreaseChapter.name}"] = None
        if self.options.ng_plus.value:
            slot_data["SETTINGS:NG+"] = None
        if self.options.shuffle_upgrades.value:
            slot_data[f"SETTINGS:{ShuffleSpiritsUpgrades.name}"] = None
        if self.options.force_ancient_souls.value:
            slot_data[f"SETTINGS:{StartingWeaponUsesAncientSouls.name}"] = None
        if self.options.shuffle_bgm.value:
            slot_data[f"SETTINGS:{ShuffleBGM.name}"] = None
        if self.options.death_link.value:
            slot_data["SETTINGS:death_link"] = None

        if self.options.start_chapter.value != ChapterMin.default:
            slot_data[f"SETTINGS:{ChapterMin.name}"] = str(self.options.start_chapter.value)
        if self.options.max_chapter.value != ChapterMax.default:
            slot_data[f"SETTINGS:{ChapterMax.name}"] = str(self.options.max_chapter.value)
        slot_data["SETTINGS:starting_room"] = str(self.options.starting_location.value)

        for location in self.multiworld.get_locations(self.player):
            if location.show_in_spoiler and location.item is not None:
                if location.item.player == self.player:
                    slot_data[location.key()] = f"{location.item.key()}"
                else:
                    slot_data[location.key()] = (
                        f"AP.{self.multiworld.player_name[location.item.player]}"
                        f"|{location.item.game}|{location.item.name}"
                    )
        for location_name, entrance in self.randomized_entrances.items():
            slot_data[locations[location_name].key] = entrance
        return slot_data

    def get_option(self, option: Union[str, Type[Option]]) -> Option:
        if isinstance(option, str):
            return getattr(self.options, option)
        return getattr(self.options, option.name)

    def get_filler_item_name(self) -> str:
        return "Stagnant Blight x10"

    def assign_starting_items(self) -> List[str]:
        weapon_name = self.options.starting_spirit.get_starting_weapon_pool()
        if isinstance(weapon_name, list):
            weapon_name = self.random.choice(weapon_name)
        starting_weapon = self.create_item(weapon_name)
        self.multiworld.get_location("Starting Spirit", self.player).place_locked_item(starting_weapon)
        return [weapon_name]

    def write_spoiler(self, spoiler_handle: TextIO) -> None:
        super().write_spoiler(spoiler_handle)
        if self.randomized_entrances:
            key_to_names = {key: name for name, key in el.items()}
            spoiler_handle.write(f"\n\nEntrance Randomizer ({self.multiworld.player_name[self.player]}):\n\n")
            spoiler_handle.writelines(
                [
                    f"{location_name}: {key_to_names.get(entrance, entrance)}\n"
                    for location_name, entrance in self.randomized_entrances.items()
                ]
            )
