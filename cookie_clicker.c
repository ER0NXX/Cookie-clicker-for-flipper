#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>
#include <furi_hal_rtc.h>
#include <furi_hal_random.h>
#include <core/common_defines.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define APP_TAG "CookieClicker"
#define APP_VERSION "1.1V"
#define APP_UPDATE_DATE "02-12-2026"
#define FLIPPER_VERSION_BY "Eronxx"
#define SAVE_PATH APP_DATA_PATH("cookie_clicker/save.bin")
#define SAVE_DIR APP_DATA_PATH("cookie_clicker")
#define SAVE_MAGIC 0x43434B52U
#define SAVE_VERSION 5U
#define OFFLINE_LIMIT_SECONDS (24U * 60U * 60U)
/* All cookie values are stored in tenths of a cookie: 10 tenths = 1.0 cookie */
#define TENTHS_PER_COOKIE 10ULL
#define PRESTIGE_REQUIREMENT (1000000ULL * TENTHS_PER_COOKIE)
#define BUILDING_LIMIT 1000U
#define STATUS_CAPACITY 64U
#define SHOP_VISIBLE_ROWS 4U

typedef enum {
    DashboardViewId,
    SettingsViewId,
} AppViewId;

typedef enum {
    ShopTabBuildings = 0,
    ShopTabUpgrades = 1,
    ShopTabCount = 2,
} ShopTab;

typedef enum {
    BuyModeOne = 0,
    BuyModeTen = 1,
    BuyModeMax = 2,
    BuyModeCount = 3,
} BuyMode;

typedef enum {
    SettingsTabOptions = 0,
    SettingsTabStats = 1,
    SettingsTabAchievements = 2,
    SettingsTabPrestige = 3,
    SettingsTabInfo = 4,
    SettingsTabCount = 5,
} SettingsTab;

typedef enum {
    BonusNone = 0,
    BonusFrenzy = 1,        /* 7x cookies per second */
    BonusClickFrenzy = 2,   /* 7x cookies per click */
    BonusBuildingBoost = 3, /* +1% CpS per building owned */
} BonusType;

/*
 * Dashboard focus indices:
 *   0 = Big Cookie / BAKE button
 *   1 = CFG button (top right)
 *   2 = GOLD button (only when bonus_available == true)
 *   shop_tab_index = Selectable BLD | UPG tab bar
 *   shop_list_start + i = Shop item i in active tab
 */
typedef enum {
    EventClick = 1,
    EventBonus,
    EventNavigateUp,
    EventNavigateDown,
    EventNavigateLeft,
    EventNavigateRight,
    EventSwitchShopTab,
    EventOpenSettings,
    EventCloseSettings,
    EventSettingsLeft,
    EventSettingsRight,
    EventSettingsUp,
    EventSettingsDown,
    EventSettingsOk,
    EventQuit,
    EventDashboardBuildingBase = 500,
    EventDashboardBuyMaxBuildingBase = 520,
    EventDashboardUpgradeBase = 540,
} GameEvent;

typedef enum {
    BuildingCursor,
    BuildingGrandma,
    BuildingFarm,
    BuildingMine,
    BuildingFactory,
    BuildingBank,
    BuildingTemple,
    BuildingWizardTower,
    BuildingShipment,
    BuildingAlchemyLab,
    BuildingAntimatterCondenser,
    BuildingPrism,
    BuildingCount,
} BuildingIndex;

typedef enum {
    UpgradeReinforcedIndexFinger,
    UpgradeCarpalTunnelCream,
    UpgradeAmbidextrous,
    UpgradeForwardsFromGrandmas,
    UpgradeSteelPlatedRollingPins,
    UpgradeLubricatedDentures,
    UpgradeCheapHoes,
    UpgradeFertilizer,
    UpgradeSugarGas,
    UpgradeMegadrill,
    UpgradeUltradrill,
    UpgradeSturdierConveyorBelts,
    UpgradeChildLabor,
    UpgradeSweatshop,
    UpgradeGoldenCookieBoost,
    UpgradeLuckyDay,
    UpgradeBankInterest,
    UpgradeTempleBlessing,
    UpgradeWizardMana,
    UpgradeShipmentWarp,
    UpgradeAlchemyPhilosopher,
    UpgradeAntimatterCore,
    UpgradePrismLight,
    UpgradeThousandFingers,
    UpgradeCount,
} UpgradeIndex;

typedef enum {
    AchievementWakeAndBake,
    AchievementMakingSomeDough,
    AchievementSoBakedRightNow,
    AchievementFledglingBakery,
    AchievementAffluentBakery,
    AchievementWorldFamous,
    AchievementClicktastic,
    AchievementClickathlon,
    AchievementClickCommand,
    AchievementFirstBuilding,
    AchievementTenBuildings,
    AchievementFiftyBuildings,
    AchievementHundredBuildings,
    AchievementTwoFiftyBuildings,
    AchievementNeverendingCycle,
    AchievementCount,
} AchievementIndex;

typedef struct {
    uint64_t cookies_tenths;
    uint64_t total_baked_tenths;
    uint64_t run_baked_tenths;
    uint64_t clicks;
    uint32_t buildings[BuildingCount];
    uint32_t upgrades;
    uint32_t achievements;
    uint32_t prestige;
} GameState;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t saved_at;
    uint32_t bonus_timer;
    uint32_t bonus_remaining;
    uint8_t bonus_type;
    uint8_t bonus_available;
    uint8_t autosave_enabled;
    uint8_t buy_mode;
    GameState game;
    uint32_t checksum;
} SaveData;

typedef struct {
    uint64_t cookies_tenths;
    uint64_t cps_tenths;
    uint32_t prestige;
    uint32_t bonus_remaining;
    BonusType bonus_type;
    uint32_t selection;
    ShopTab active_tab;
    BuyMode buy_mode;
    uint8_t click_anim;
    uint8_t cursor_orbit_phase;
    bool bonus_available;
    GameState game;
} DashboardModel;

typedef struct {
    SettingsTab active_tab;
    SettingsTab selected_tab;
    bool tab_focus;
    uint32_t row_selection;
    bool reset_armed;
    bool autosave_enabled;
    BuyMode buy_mode;
    uint64_t cps_tenths;
    uint64_t cpc_tenths;
    char status[STATUS_CAPACITY];
    GameState game;
} SettingsModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    View* dashboard;
    View* settings_view;
    Storage* storage;
    GameState game;
    char status[STATUS_CAPACITY];
    uint32_t bonus_timer;
    uint32_t bonus_remaining;
    BonusType bonus_type;
    uint32_t tick_count;
    uint32_t dashboard_selection;
    ShopTab dashboard_tab;
    BuyMode buy_mode;
    SettingsTab settings_tab;
    SettingsTab settings_selected_tab;
    bool settings_tab_focus;
    uint32_t settings_row;
    uint8_t cursor_orbit_phase;
    bool reset_armed;
    bool in_settings;
    uint8_t click_anim;
    bool bonus_available;
    bool dashboard_bonus_was_available;
    bool autosave_enabled;
} CookieClickerApp;

typedef struct {
    const char* name;
    const char* short_name;
    uint64_t base_cost_tenths;
    uint64_t base_cps_tenths;
    uint64_t unlock_cookies_tenths;
} BuildingInfo;

typedef struct {
    const char* name;
    const char* short_name;
    uint64_t cost_tenths;
    uint8_t click_multiplier;
    uint8_t production_multiplier;
    uint8_t required_building;
    uint16_t required_building_count;
} UpgradeInfo;

static const BuildingInfo building_info[BuildingCount] = {
    {"Cursor", "Cur", 15ULL * TENTHS_PER_COOKIE, 1ULL, 0ULL}, /* 0.1 cookie/s */
    {"Grandma", "Grm", 100ULL * TENTHS_PER_COOKIE, 10ULL, 50ULL * TENTHS_PER_COOKIE}, /* 1 cookie/s */
    {"Farm", "Frm", 1100ULL * TENTHS_PER_COOKIE, 80ULL, 500ULL * TENTHS_PER_COOKIE}, /* 8 cookies/s */
    {"Mine", "Min", 12000ULL * TENTHS_PER_COOKIE, 470ULL, 5000ULL * TENTHS_PER_COOKIE}, /* 47 cookies/s */
    {"Factory", "Fct", 130000ULL * TENTHS_PER_COOKIE, 2600ULL, 50000ULL * TENTHS_PER_COOKIE}, /* 260 cookies/s */
    {"Bank", "Bnk", 1400000ULL * TENTHS_PER_COOKIE, 14000ULL, 500000ULL * TENTHS_PER_COOKIE}, /* 1,400 cookies/s */
    {"Temple", "Tmp", 20000000ULL * TENTHS_PER_COOKIE, 78000ULL, 7500000ULL * TENTHS_PER_COOKIE}, /* 7,800 cookies/s */
    {"Wizard Tower", "Wiz", 330000000ULL * TENTHS_PER_COOKIE, 440000ULL, 100000000ULL * TENTHS_PER_COOKIE}, /* 44,000 cookies/s */
    {"Shipment", "Shp", 5100000000ULL * TENTHS_PER_COOKIE, 2600000ULL, 1000000000ULL * TENTHS_PER_COOKIE}, /* 260,000 cookies/s */
    {"Alchemy Lab", "Alc", 75000000000ULL * TENTHS_PER_COOKIE, 16000000ULL, 25000000000ULL * TENTHS_PER_COOKIE}, /* 1.6M cookies/s */
    {"Antimatter Condenser", "Ant", 170000000000000ULL * TENTHS_PER_COOKIE, 4300000000ULL, 50000000000000ULL * TENTHS_PER_COOKIE}, /* 430M cookies/s */
    {"Prism", "Prs", 2100000000000000ULL * TENTHS_PER_COOKIE, 29000000000ULL, 500000000000000ULL * TENTHS_PER_COOKIE}, /* 2.9B cookies/s */
};

static const UpgradeInfo upgrade_info[UpgradeCount] = {
    {"Reinforced index finger", "Finger", 100ULL * TENTHS_PER_COOKIE, 2, 1, BuildingCursor, 1},
    {"Carpal tunnel cream", "Cream", 500ULL * TENTHS_PER_COOKIE, 2, 1, BuildingCursor, 1},
    {"Ambidextrous", "Ambi", 10000ULL * TENTHS_PER_COOKIE, 2, 1, BuildingCursor, 10},
    {"Forwards from grandmas", "GrmUp", 1000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingGrandma, 1},
    {"Steel-plated rolling pins", "Pins", 5000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingGrandma, 5},
    {"Lubricated dentures", "Dentr", 50000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingGrandma, 25},
    {"Cheap hoes", "Hoes", 11000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingFarm, 1},
    {"Fertilizer", "Fert", 55000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingFarm, 5},
    {"Sugar gas", "Gas", 250000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingFarm, 25},
    {"Megadrill", "Drill", 120000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingMine, 1},
    {"Ultradrill", "Ultra", 600000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingMine, 5},
    {"Sturdier conveyor belts", "Belts", 1300000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingFactory, 1},
    {"Child labor", "Child", 6500000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingFactory, 5},
    {"Sweatshop", "Sweat", 32000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingFactory, 25},
    {"Golden cookie boost", "Gold+", 777777ULL * TENTHS_PER_COOKIE, 2, 1, BuildingCursor, 0},
    {"Lucky day", "Lucky", 7777777ULL * TENTHS_PER_COOKIE, 2, 2, BuildingCursor, 0},
    {"Bank interest", "Intrst", 14000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingBank, 1},
    {"Temple blessing", "Bless", 200000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingTemple, 1},
    {"Wizard mana", "Mana", 3300000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingWizardTower, 1},
    {"Shipment warp", "Warp", 51000000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingShipment, 1},
    {"Alchemy philosopher", "Phil", 750000000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingAlchemyLab, 1},
    {"Antimatter core", "Core", 1700000000000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingAntimatterCondenser, 1},
    {"Prism light", "Light", 21000000000000000ULL * TENTHS_PER_COOKIE, 1, 2, BuildingPrism, 1},
    {"Thousand fingers", "1KFing", 5000000000ULL * TENTHS_PER_COOKIE, 3, 1, BuildingCursor, 25},
};

static const char* const achievement_names[AchievementCount] = {
    "Wake and bake (1)",
    "Making some dough (100)",
    "So baked right now (1K)",
    "Fledgling bakery (10K)",
    "Affluent bakery (1M)",
    "World famous (1B)",
    "Clicktastic (100)",
    "Clickathlon (1K)",
    "Click command (10K)",
    "First building (1)",
    "Ten buildings (10)",
    "Fifty buildings (50)",
    "Hundred buildings (100)",
    "Two-fifty buildings (250)",
    "Neverending cycle",
};

static uint64_t saturating_add(uint64_t left, uint64_t right) {
    return UINT64_MAX - left < right ? UINT64_MAX : left + right;
}

static uint64_t saturating_multiply(uint64_t left, uint64_t right) {
    return right != 0 && left > UINT64_MAX / right ? UINT64_MAX : left * right;
}

static uint64_t building_total(const GameState* game) {
    uint64_t total = 0;
    for(uint32_t i = 0; i < BuildingCount; ++i) {
        total += game->buildings[i];
    }
    return total;
}

static bool is_building_unlocked(const GameState* game, uint32_t index) {
    if(index >= BuildingCount) return false;
    return game->total_baked_tenths >= building_info[index].unlock_cookies_tenths ||
           game->buildings[index] > 0;
}

static uint32_t unlocked_building_count(const GameState* game) {
    uint32_t count = 0;
    for(uint32_t i = 0; i < BuildingCount; ++i) {
        if(is_building_unlocked(game, i)) count++;
    }
    return count;
}

static uint32_t nth_unlocked_building_index(const GameState* game, uint32_t nth) {
    uint32_t seen = 0;
    for(uint32_t i = 0; i < BuildingCount; ++i) {
        if(is_building_unlocked(game, i)) {
            if(seen == nth) return i;
            seen++;
        }
    }
    return 0U;
}

static bool is_upgrade_unlocked_and_available(const GameState* game, uint32_t index) {
    if(index >= UpgradeCount) return false;
    if((game->upgrades & (1U << index)) != 0U) return false;
    const uint8_t req_b = upgrade_info[index].required_building;
    const uint16_t req_c = upgrade_info[index].required_building_count;
    if(req_c == 0U) return true;
    if(req_b < BuildingCount && game->buildings[req_b] >= req_c) return true;
    return game->total_baked_tenths >= upgrade_info[index].cost_tenths / 2ULL;
}

static uint32_t available_upgrade_count(const GameState* game) {
    uint32_t count = 0;
    for(uint32_t i = 0; i < UpgradeCount; ++i) {
        if(is_upgrade_unlocked_and_available(game, i)) count++;
    }
    return count;
}

static uint32_t nth_available_upgrade_index(const GameState* game, uint32_t nth) {
    uint32_t seen = 0;
    for(uint32_t i = 0; i < UpgradeCount; ++i) {
        if(is_upgrade_unlocked_and_available(game, i)) {
            if(seen == nth) return i;
            seen++;
        }
    }
    return 0U;
}

static uint32_t pending_prestige_gain(const GameState* game) {
    if(game->run_baked_tenths < PRESTIGE_REQUIREMENT) return 0U;
    const uint64_t gain = game->run_baked_tenths / PRESTIGE_REQUIREMENT;
    return gain > 999999ULL ? 999999U : (uint32_t)gain;
}

static void format_compact_tenths(uint64_t tenths, char* output, size_t output_size) {
    static const struct {
        uint64_t threshold_tenths;
        char suffix;
    } suffixes[] = {
        {1000000000000ULL * TENTHS_PER_COOKIE, 'T'},
        {1000000000ULL * TENTHS_PER_COOKIE, 'B'},
        {1000000ULL * TENTHS_PER_COOKIE, 'M'},
        {1000ULL * TENTHS_PER_COOKIE, 'K'},
    };

    for(size_t i = 0; i < COUNT_OF(suffixes); ++i) {
        if(tenths >= suffixes[i].threshold_tenths) {
            const uint64_t whole = tenths / suffixes[i].threshold_tenths;
            if(whole >= 1000) {
                (void)snprintf(output, output_size, "MAX");
            } else if(whole < 10) {
                const uint64_t decimal =
                    ((tenths % suffixes[i].threshold_tenths) * 10ULL) / suffixes[i].threshold_tenths;
                (void)snprintf(
                    output,
                    output_size,
                    "%llu.%llu%c",
                    (unsigned long long)whole,
                    (unsigned long long)decimal,
                    suffixes[i].suffix);
            } else {
                (void)snprintf(
                    output,
                    output_size,
                    "%llu%c",
                    (unsigned long long)whole,
                    suffixes[i].suffix);
            }
            return;
        }
    }

    const uint64_t whole_cookies = tenths / TENTHS_PER_COOKIE;
    const uint64_t rem_tenths = tenths % TENTHS_PER_COOKIE;
    if(whole_cookies < 100ULL && rem_tenths != 0ULL) {
        (void)snprintf(
            output,
            output_size,
            "%llu.%llu",
            (unsigned long long)whole_cookies,
            (unsigned long long)rem_tenths);
    } else {
        (void)snprintf(output, output_size, "%llu", (unsigned long long)whole_cookies);
    }
}

static uint32_t count_achievements(const GameState* game) {
    uint32_t count = 0;
    for(uint32_t i = 0; i < AchievementCount; ++i) {
        if(game->achievements & (1U << i)) count++;
    }
    return count;
}

static uint64_t milk_bonus_percent(const GameState* game) {
    return (uint64_t)count_achievements(game) * 2ULL;
}

static uint64_t production_multiplier_percent(const GameState* game) {
    return 100ULL + (uint64_t)game->prestige * 25ULL + milk_bonus_percent(game);
}

static uint64_t cookies_per_second_tenths(const CookieClickerApp* app, bool include_bonus) {
    uint64_t base = 0;
    for(uint32_t i = 0; i < BuildingCount; ++i) {
        base = saturating_add(
            base,
            saturating_multiply(app->game.buildings[i], building_info[i].base_cps_tenths));
    }

    for(uint32_t i = 0; i < UpgradeCount; ++i) {
        if(app->game.upgrades & (1U << i)) {
            base = saturating_multiply(base, upgrade_info[i].production_multiplier);
        }
    }

    base = saturating_multiply(base, production_multiplier_percent(&app->game)) / 100ULL;
    if(include_bonus && app->bonus_remaining > 0) {
        if(app->bonus_type == BonusFrenzy) {
            base = saturating_multiply(base, 7);
        } else if(app->bonus_type == BonusBuildingBoost) {
            const uint64_t extra_pct = 100ULL + building_total(&app->game);
            base = saturating_multiply(base, extra_pct) / 100ULL;
        }
    }
    return base;
}

static uint64_t cookies_per_click_tenths(const CookieClickerApp* app) {
    uint64_t power = TENTHS_PER_COOKIE; /* 1.0 cookie base click */
    if((app->game.upgrades & (1U << UpgradeThousandFingers)) != 0U) {
        uint64_t non_cursor_buildings = building_total(&app->game);
        if(non_cursor_buildings >= app->game.buildings[BuildingCursor]) {
            non_cursor_buildings -= app->game.buildings[BuildingCursor];
        }
        power = saturating_add(power, non_cursor_buildings);
    }
    for(uint32_t i = 0; i < UpgradeCount; ++i) {
        if(app->game.upgrades & (1U << i)) {
            power = saturating_multiply(power, upgrade_info[i].click_multiplier);
        }
    }
    power = saturating_multiply(power, production_multiplier_percent(&app->game)) / 100ULL;
    if(app->bonus_remaining > 0 && app->bonus_type == BonusClickFrenzy) {
        power = saturating_multiply(power, 7);
    }
    return power;
}

static uint64_t building_cost_tenths(const GameState* game, uint32_t index) {
    uint64_t cost = building_info[index].base_cost_tenths;
    for(uint32_t i = 0; i < game->buildings[index] && i < BUILDING_LIMIT; ++i) {
        if(cost > UINT64_MAX / 115ULL) return UINT64_MAX;
        cost = (cost * 115ULL + 99ULL) / 100ULL;
    }
    return cost;
}

static uint32_t dashboard_shop_tab_index(bool bonus_available) {
    return bonus_available ? 3U : 2U;
}

static uint32_t dashboard_shop_list_start(bool bonus_available) {
    return dashboard_shop_tab_index(bonus_available) + 1U;
}

static uint32_t dashboard_tab_item_count(const GameState* game, ShopTab tab) {
    if(tab == ShopTabBuildings) return unlocked_building_count(game);
    return available_upgrade_count(game);
}

static uint32_t dashboard_item_count(const CookieClickerApp* app) {
    return dashboard_shop_list_start(app->bonus_available) +
           dashboard_tab_item_count(&app->game, app->dashboard_tab);
}

static void draw_building_icon(Canvas* canvas, uint32_t building_idx, int32_t x, int32_t y) {
    switch(building_idx) {
    case BuildingCursor:
        canvas_draw_line(canvas, x + 2, y + 1, x + 2, y + 7);
        canvas_draw_line(canvas, x + 2, y + 1, x + 6, y + 4);
        canvas_draw_line(canvas, x + 2, y + 4, x + 5, y + 4);
        break;
    case BuildingGrandma:
        canvas_draw_disc(canvas, x + 4, y + 4, 2);
        canvas_draw_disc(canvas, x + 2, y + 2, 1);
        canvas_draw_line(canvas, x + 1, y + 7, x + 7, y + 7);
        break;
    case BuildingFarm:
        canvas_draw_line(canvas, x + 4, y + 7, x + 4, y + 1);
        canvas_draw_line(canvas, x + 2, y + 3, x + 6, y + 3);
        canvas_draw_line(canvas, x + 2, y + 5, x + 6, y + 5);
        break;
    case BuildingMine:
        canvas_draw_line(canvas, x + 2, y + 7, x + 6, y + 3);
        canvas_draw_line(canvas, x + 3, y + 1, x + 7, y + 5);
        break;
    case BuildingFactory:
        canvas_draw_frame(canvas, x + 1, y + 4, 6, 4);
        canvas_draw_box(canvas, x + 5, y + 1, 2, 3);
        break;
    case BuildingBank:
        canvas_draw_line(canvas, x + 1, y + 3, x + 4, y + 1);
        canvas_draw_line(canvas, x + 4, y + 1, x + 7, y + 3);
        canvas_draw_line(canvas, x + 2, y + 3, x + 2, y + 7);
        canvas_draw_line(canvas, x + 6, y + 3, x + 6, y + 7);
        canvas_draw_line(canvas, x + 1, y + 7, x + 7, y + 7);
        break;
    case BuildingTemple:
        canvas_draw_line(canvas, x + 4, y + 1, x + 1, y + 7);
        canvas_draw_line(canvas, x + 4, y + 1, x + 7, y + 7);
        canvas_draw_line(canvas, x + 1, y + 7, x + 7, y + 7);
        canvas_draw_dot(canvas, x + 4, y + 4);
        break;
    case BuildingWizardTower:
        canvas_draw_line(canvas, x + 4, y + 1, x + 2, y + 5);
        canvas_draw_line(canvas, x + 4, y + 1, x + 6, y + 5);
        canvas_draw_line(canvas, x + 1, y + 5, x + 7, y + 5);
        canvas_draw_line(canvas, x + 4, y + 5, x + 4, y + 7);
        break;
    case BuildingShipment:
        canvas_draw_circle(canvas, x + 4, y + 4, 3);
        canvas_draw_line(canvas, x + 1, y + 4, x + 7, y + 4);
        break;
    case BuildingAlchemyLab:
        canvas_draw_line(canvas, x + 3, y + 1, x + 5, y + 1);
        canvas_draw_line(canvas, x + 3, y + 1, x + 2, y + 7);
        canvas_draw_line(canvas, x + 5, y + 1, x + 6, y + 7);
        canvas_draw_line(canvas, x + 2, y + 7, x + 6, y + 7);
        break;
    case BuildingAntimatterCondenser:
        canvas_draw_circle(canvas, x + 4, y + 4, 3);
        canvas_draw_line(canvas, x + 2, y + 2, x + 6, y + 6);
        canvas_draw_line(canvas, x + 6, y + 2, x + 2, y + 6);
        break;
    case BuildingPrism:
    default:
        canvas_draw_line(canvas, x + 4, y + 1, x + 1, y + 6);
        canvas_draw_line(canvas, x + 4, y + 1, x + 7, y + 6);
        canvas_draw_line(canvas, x + 1, y + 6, x + 7, y + 6);
        break;
    }
}

static void draw_upgrade_icon(Canvas* canvas, uint32_t upgrade_idx, int32_t x, int32_t y) {
    if(upgrade_idx < 3U || upgrade_idx == UpgradeThousandFingers) {
        canvas_draw_line(canvas, x + 4, y + 1, x + 4, y + 7);
        canvas_draw_line(canvas, x + 1, y + 4, x + 7, y + 4);
    } else if(upgrade_idx == UpgradeGoldenCookieBoost || upgrade_idx == UpgradeLuckyDay) {
        canvas_draw_circle(canvas, x + 4, y + 4, 3);
        canvas_draw_dot(canvas, x + 4, y + 4);
    } else {
        canvas_draw_line(canvas, x + 4, y + 1, x + 7, y + 4);
        canvas_draw_line(canvas, x + 7, y + 4, x + 4, y + 7);
        canvas_draw_line(canvas, x + 4, y + 7, x + 1, y + 4);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    }
}

static void draw_orbiting_cursors(
    Canvas* canvas,
    int32_t cx,
    int32_t cy,
    uint32_t cursor_count,
    uint8_t phase) {
    static const int8_t dx_table[12] = {0, 9, 16, 19, 16, 9, 0, -9, -16, -19, -16, -9};
    static const int8_t dy_table[12] = {-19, -16, -9, 0, 9, 16, 19, 16, 9, 0, -9, -16};

    if(cursor_count == 0U) return;
    const uint32_t visual_cursors = cursor_count > 12U ? 12U : cursor_count;

    canvas_set_color(canvas, ColorBlack);
    for(uint32_t i = 0; i < visual_cursors; ++i) {
        const uint32_t slot = (i * 12U / visual_cursors + phase) % 12U;
        const int32_t px = cx + dx_table[slot];
        const int32_t py = cy + dy_table[slot];
        if(px >= 1 && px <= 56 && py >= 13 && py <= 51) {
            canvas_draw_disc(canvas, px, py, 1);
            canvas_draw_dot(canvas, px + dx_table[slot] / 19, py + dy_table[slot] / 19);
        }
    }
}

static void draw_cookie_art(
    Canvas* canvas,
    int32_t cx,
    int32_t cy,
    bool pressed,
    bool selected,
    uint32_t cursor_count,
    uint8_t orbit_phase) {
    const int32_t radius = pressed ? 11 : 12;

    draw_orbiting_cursors(canvas, cx, cy, cursor_count, orbit_phase);

    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_circle(canvas, cx, cy, radius + 2);
    }

    canvas_draw_disc(canvas, cx, cy, radius);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_circle(canvas, cx, cy, radius - 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, cx, cy, radius - 3);

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, cx - 4, cy - 3, 2);
    canvas_draw_disc(canvas, cx + 4, cy - 4, 2);
    canvas_draw_disc(canvas, cx + 4, cy + 2, 2);
    canvas_draw_disc(canvas, cx - 4, cy + 3, 2);
    canvas_draw_disc(canvas, cx + 1, cy + 5, 1);
    canvas_draw_dot(canvas, cx - 1, cy - 1);
    canvas_draw_dot(canvas, cx + 2, cy + 3);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_small_button(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t width,
    uint8_t height,
    bool selected,
    bool highlight,
    const char* text) {
    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_rbox(canvas, x, y, width, height, 1);
        canvas_set_color(canvas, ColorWhite);
    } else if(highlight) {
        canvas_draw_rbox(canvas, x, y, width, height, 1);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rframe(canvas, x + 1, y + 1, width - 2, height - 2, 1);
    } else {
        canvas_draw_rframe(canvas, x, y, width, height, 1);
    }
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str_aligned(
        canvas, x + width / 2, y + height / 2 + 1, AlignCenter, AlignCenter, text);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_shop_tabs(Canvas* canvas, ShopTab active_tab, bool tab_bar_selected) {
    static const char* const tab_labels[ShopTabCount] = {
        "BLD",
        "UPG",
    };

    const int32_t start_x = 60;
    const int32_t y = 13;
    const uint8_t tab_w = 33;
    const uint8_t tab_h = 10;

    for(uint32_t i = 0; i < ShopTabCount; ++i) {
        const int32_t x = start_x + (int32_t)i * (tab_w + 1);
        const bool active = ((uint32_t)active_tab == i);

        canvas_set_color(canvas, ColorBlack);
        if(active) {
            canvas_draw_rbox(canvas, x, y, tab_w, tab_h, 1);
            canvas_set_color(canvas, ColorWhite);
            if(tab_bar_selected) {
                canvas_draw_rframe(canvas, x + 1, y + 1, tab_w - 2, tab_h - 2, 1);
            }
        } else {
            canvas_draw_rframe(canvas, x, y, tab_w, tab_h, 1);
        }

        char text[12];
        if(active && tab_bar_selected) {
            (void)snprintf(text, sizeof(text), "[%s]", tab_labels[i]);
        } else {
            (void)snprintf(text, sizeof(text), "%s", tab_labels[i]);
        }

        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str_aligned(
            canvas, x + tab_w / 2, y + tab_h / 2 + 1, AlignCenter, AlignCenter, text);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_shop_item(
    Canvas* canvas,
    const DashboardModel* model,
    uint32_t item_index,
    int32_t y,
    bool selected) {
    char label[STATUS_CAPACITY];
    bool affordable = false;
    bool is_building = (model->active_tab == ShopTabBuildings);
    uint32_t building_idx = 0U;
    uint32_t upgrade_idx = 0U;

    if(is_building) {
        building_idx = nth_unlocked_building_index(&model->game, item_index);
        const uint64_t cost_tenths = building_cost_tenths(&model->game, building_idx);
        char cost[12];
        format_compact_tenths(cost_tenths, cost, sizeof(cost));
        affordable = model->cookies_tenths >= cost_tenths &&
                     model->game.buildings[building_idx] < BUILDING_LIMIT;
        (void)snprintf(
            label,
            sizeof(label),
            "%s %s %lu",
            building_info[building_idx].short_name,
            cost,
            (unsigned long)model->game.buildings[building_idx]);
    } else {
        upgrade_idx = nth_available_upgrade_index(&model->game, item_index);
        char cost[12];
        format_compact_tenths(upgrade_info[upgrade_idx].cost_tenths, cost, sizeof(cost));
        affordable = model->cookies_tenths >= upgrade_info[upgrade_idx].cost_tenths;
        (void)snprintf(
            label, sizeof(label), "%s %s", upgrade_info[upgrade_idx].short_name, cost);
    }

    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_rbox(canvas, 60, y, 65, 9, 1);
        canvas_set_color(canvas, ColorWhite);
        if(is_building) {
            draw_building_icon(canvas, building_idx, 61, y);
        } else {
            draw_upgrade_icon(canvas, upgrade_idx, 61, y);
        }
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 70, y + 7, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        if(affordable) {
            canvas_draw_rframe(canvas, 60, y, 65, 9, 1);
        }
        if(is_building) {
            draw_building_icon(canvas, building_idx, 61, y);
        } else {
            draw_upgrade_icon(canvas, upgrade_idx, 61, y);
        }
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 70, y + 7, label);
    }
}

static void dashboard_draw_callback(Canvas* canvas, void* model_pointer) {
    const DashboardModel* model = model_pointer;
    char balance[16];
    char cps[16];
    char status_line[STATUS_CAPACITY];
    format_compact_tenths(model->cookies_tenths, balance, sizeof(balance));
    format_compact_tenths(model->cps_tenths, cps, sizeof(cps));

    if(model->bonus_remaining > 0 && model->bonus_type == BonusFrenzy) {
        (void)snprintf(status_line, sizeof(status_line), "%s (%s/s x7)", balance, cps);
    } else if(model->bonus_remaining > 0 && model->bonus_type == BonusClickFrenzy) {
        (void)snprintf(status_line, sizeof(status_line), "%s (%s/s Cx7)", balance, cps);
    } else if(model->bonus_remaining > 0 && model->bonus_type == BonusBuildingBoost) {
        (void)snprintf(status_line, sizeof(status_line), "%s (%s/s B+)", balance, cps);
    } else if(model->prestige > 0) {
        (void)snprintf(
            status_line,
            sizeof(status_line),
            "%s (%s/s P%lu)",
            balance,
            cps,
            (unsigned long)model->prestige);
    } else {
        (void)snprintf(status_line, sizeof(status_line), "%s (%s/s)", balance, cps);
    }

    canvas_clear(canvas);

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 12);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 3, 9, status_line);

    if(model->selection == 1) {
        canvas_draw_rbox(canvas, 96, 1, 30, 10, 1);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_str_aligned(canvas, 111, 7, AlignCenter, AlignCenter, "CFG");
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, 96, 1, 30, 10, 1);
        canvas_draw_str_aligned(canvas, 111, 7, AlignCenter, AlignCenter, "CFG");
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 58, 12, 58, 63);

    draw_cookie_art(
        canvas,
        29,
        32,
        model->click_anim > 0,
        model->selection == 0,
        model->game.buildings[BuildingCursor],
        model->cursor_orbit_phase);

    if(model->bonus_available) {
        draw_small_button(canvas, 2, 53, 26, 9, model->selection == 0, false, "BAKE");
        draw_small_button(canvas, 30, 53, 26, 9, model->selection == 2, true, "GOLD");
    } else {
        draw_small_button(canvas, 4, 53, 50, 9, model->selection == 0, false, "BAKE");
    }

    const uint32_t shop_tab_idx = dashboard_shop_tab_index(model->bonus_available);
    const uint32_t shop_list_start = dashboard_shop_list_start(model->bonus_available);
    draw_shop_tabs(canvas, model->active_tab, model->selection == shop_tab_idx);

    const uint32_t tab_count = dashboard_tab_item_count(&model->game, model->active_tab);

    if(tab_count == 0U) {
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 62, 36, "ALL BOUGHT!");
    } else {
        uint32_t selected_in_tab =
            model->selection >= shop_list_start ? model->selection - shop_list_start : 0U;
        if(selected_in_tab >= tab_count) selected_in_tab = tab_count - 1U;
        const uint32_t first_row = (selected_in_tab / SHOP_VISIBLE_ROWS) * SHOP_VISIBLE_ROWS;

        for(uint32_t row = 0; row < SHOP_VISIBLE_ROWS; ++row) {
            const uint32_t item_index = first_row + row;
            if(item_index >= tab_count) break;
            const int32_t y = 25 + (int32_t)row * 10;
            const bool selected = (model->selection == shop_list_start + item_index);
            draw_shop_item(canvas, model, item_index, y, selected);
        }

        if(tab_count > SHOP_VISIBLE_ROWS) {
            canvas_set_color(canvas, ColorBlack);
            /* Right-edge scrollbar track & thumb */
            const int32_t track_y = 25;
            const int32_t track_h = 38;
            const int32_t thumb_h = (int32_t)((track_h * SHOP_VISIBLE_ROWS) / tab_count);
            const int32_t safe_thumb_h = thumb_h < 6 ? 6 : thumb_h;
            const int32_t max_offset = track_h - safe_thumb_h;
            const int32_t thumb_y =
                track_y + (int32_t)((selected_in_tab * (uint32_t)max_offset) / (tab_count - 1U));
            canvas_draw_line(canvas, 127, track_y, 127, track_y + track_h);
            canvas_draw_box(canvas, 126, thumb_y, 2, safe_thumb_h);
        }
    }
}

static bool dashboard_input_callback(InputEvent* event, void* context) {
    CookieClickerApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat &&
       event->type != InputTypeLong) {
        return false;
    }
    if(event->type == InputTypeRepeat && event->key != InputKeyUp && event->key != InputKeyDown &&
       event->key != InputKeyOk) {
        return false;
    }
    if(event->type == InputTypeLong && event->key != InputKeyOk) {
        return false;
    }

    const uint32_t shop_tab_idx = dashboard_shop_tab_index(app->bonus_available);
    const uint32_t shop_list_start = dashboard_shop_list_start(app->bonus_available);

    if(event->key == InputKeyLeft) {
        view_dispatcher_send_custom_event(app->dispatcher, EventNavigateLeft);
        return true;
    }
    if(event->key == InputKeyRight) {
        view_dispatcher_send_custom_event(app->dispatcher, EventNavigateRight);
        return true;
    }
    if(event->key == InputKeyUp) {
        view_dispatcher_send_custom_event(app->dispatcher, EventNavigateUp);
        return true;
    }
    if(event->key == InputKeyDown) {
        view_dispatcher_send_custom_event(app->dispatcher, EventNavigateDown);
        return true;
    }
    if(event->key == InputKeyOk) {
        const uint32_t selection = app->dashboard_selection;
        uint32_t event_to_send;
        if(selection == 0) {
            event_to_send = EventClick;
        } else if(selection == 1) {
            event_to_send = EventOpenSettings;
        } else if(app->bonus_available && selection == 2) {
            event_to_send = EventBonus;
        } else if(selection == shop_tab_idx) {
            event_to_send = EventSwitchShopTab;
        } else {
            const uint32_t item_index = selection - shop_list_start;
            if(app->dashboard_tab == ShopTabBuildings) {
                const uint32_t building_idx = nth_unlocked_building_index(&app->game, item_index);
                if(event->type == InputTypeLong) {
                    event_to_send = EventDashboardBuyMaxBuildingBase + building_idx;
                } else {
                    event_to_send = EventDashboardBuildingBase + building_idx;
                }
            } else {
                event_to_send =
                    EventDashboardUpgradeBase + nth_available_upgrade_index(&app->game, item_index);
            }
        }
        view_dispatcher_send_custom_event(app->dispatcher, event_to_send);
        return true;
    }
    if(event->key == InputKeyBack) {
        view_dispatcher_send_custom_event(app->dispatcher, EventQuit);
        return true;
    }
    return false;
}

static uint32_t settings_tab_row_count(SettingsTab tab) {
    if(tab == SettingsTabOptions) return 4U;
    if(tab == SettingsTabStats) return 8U;
    if(tab == SettingsTabAchievements) return AchievementCount;
    if(tab == SettingsTabPrestige) return 1U;
    if(tab == SettingsTabInfo) return 1U;
    return 1U;
}

static const char* buy_mode_label(BuyMode mode) {
    if(mode == BuyModeTen) return "Buy: 10x";
    if(mode == BuyModeMax) return "Buy: MAX";
    return "Buy: 1x";
}

static void settings_draw_callback(Canvas* canvas, void* model_pointer) {
    const SettingsModel* model = model_pointer;
    static const char* const tab_names[SettingsTabCount] = {
        "OPT",
        "STAT",
        "ACHV",
        "PRST",
        "INFO",
    };

    canvas_clear(canvas);

    const uint8_t tab_w = 25;
    for(uint32_t i = 0; i < SettingsTabCount; ++i) {
        const int32_t x = (int32_t)i * tab_w;
        const bool active = ((uint32_t)model->active_tab == i);
        const bool selected = ((uint32_t)model->selected_tab == i);
        canvas_set_color(canvas, ColorBlack);
        if(selected && model->tab_focus) {
            canvas_draw_box(canvas, x, 0, tab_w, 11);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_frame(canvas, x + 1, 1, tab_w - 2, 9);
        } else if(active) {
            canvas_draw_box(canvas, x, 0, tab_w, 11);
            canvas_set_color(canvas, ColorWhite);
        } else if(selected) {
            canvas_draw_rframe(canvas, x, 0, tab_w, 11, 1);
        } else {
            canvas_draw_frame(canvas, x, 0, tab_w, 11);
        }
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str_aligned(canvas, x + tab_w / 2, 6, AlignCenter, AlignCenter, tab_names[i]);
    }
    canvas_set_color(canvas, ColorBlack);

    if(model->active_tab == SettingsTabOptions) {
        const char* rows[4] = {
            buy_mode_label(model->buy_mode),
            model->autosave_enabled ? "Autosave: ON" : "Autosave: OFF",
            "Save now",
            model->reset_armed ? "CONFIRM WIPE!" : "Wipe save",
        };
        const uint32_t first = (model->row_selection / 3U) * 3U;
        for(uint32_t r = 0; r < 3U; ++r) {
            const uint32_t idx = first + r;
            if(idx >= 4U) break;
            const int32_t y = 15 + (int32_t)r * 12;
            const bool sel = (!model->tab_focus && model->row_selection == idx);
            if(sel) {
                canvas_draw_rbox(canvas, 4, y, 120, 10, 2);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_draw_rframe(canvas, 4, y, 120, 10, 2);
            }
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str(canvas, 8, y + 8, rows[idx]);
            canvas_set_color(canvas, ColorBlack);
        }
    } else if(model->active_tab == SettingsTabStats) {
        char lines[8][56];
        char v1[16];
        char v2[16];
        format_compact_tenths(model->game.total_baked_tenths, v1, sizeof(v1));
        (void)snprintf(lines[0], sizeof(lines[0]), "Baked all time: %s", v1);
        format_compact_tenths(model->game.run_baked_tenths, v1, sizeof(v1));
        (void)snprintf(lines[1], sizeof(lines[1]), "Baked this run: %s", v1);
        format_compact_tenths(model->game.cookies_tenths, v1, sizeof(v1));
        (void)snprintf(lines[2], sizeof(lines[2]), "Cookies in bank: %s", v1);
        format_compact_tenths(model->cps_tenths, v1, sizeof(v1));
        format_compact_tenths(model->cpc_tenths, v2, sizeof(v2));
        (void)snprintf(lines[3], sizeof(lines[3]), "CpS: %s | Click: %s", v1, v2);
        format_compact_tenths(model->game.clicks * TENTHS_PER_COOKIE, v1, sizeof(v1));
        (void)snprintf(lines[4], sizeof(lines[4]), "Cookie clicks: %s", v1);
        (void)snprintf(
            lines[5],
            sizeof(lines[5]),
            "Buildings owned: %llu",
            (unsigned long long)building_total(&model->game));
        (void)snprintf(
            lines[6],
            sizeof(lines[6]),
            "Milk: +%llu%% (%lu/%u)",
            (unsigned long long)milk_bonus_percent(&model->game),
            (unsigned long)count_achievements(&model->game),
            (unsigned)AchievementCount);
        (void)snprintf(
            lines[7],
            sizeof(lines[7]),
            "Prestige: %lu P (+%lu%%)",
            (unsigned long)model->game.prestige,
            (unsigned long)(model->game.prestige * 25U));

        const uint32_t first = (model->row_selection / 4U) * 4U;
        for(uint32_t r = 0; r < 4U; ++r) {
            const uint32_t idx = first + r;
            if(idx >= 8U) break;
            const int32_t y = 14 + (int32_t)r * 10;
            if(!model->tab_focus && idx == model->row_selection) {
                canvas_draw_rbox(canvas, 3, y, 122, 9, 1);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str(canvas, 6, y + 7, lines[idx]);
            canvas_set_color(canvas, ColorBlack);
        }
    } else if(model->active_tab == SettingsTabAchievements) {
        const uint32_t first = (model->row_selection / 4U) * 4U;
        for(uint32_t r = 0; r < 4U; ++r) {
            const uint32_t idx = first + r;
            if(idx >= AchievementCount) break;
            const int32_t y = 14 + (int32_t)r * 10;
            const bool unlocked = (model->game.achievements & (1U << idx)) != 0;
            char line[44];
            (void)snprintf(
                line, sizeof(line), "%s %s", unlocked ? "[x]" : "[ ]", achievement_names[idx]);
            if(!model->tab_focus && idx == model->row_selection) {
                canvas_draw_rbox(canvas, 3, y, 122, 9, 1);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str(canvas, 6, y + 7, line);
            canvas_set_color(canvas, ColorBlack);
        }
    } else if(model->active_tab == SettingsTabPrestige) {
        char run_buf[16];
        format_compact_tenths(model->game.run_baked_tenths, run_buf, sizeof(run_buf));
        const uint32_t gain = pending_prestige_gain(&model->game);
        const bool ascend_sel = (!model->tab_focus && model->row_selection == 0U);
        char line1[44];
        char line2[44];
        (void)snprintf(
            line1,
            sizeof(line1),
            "Prestige: %lu P (+%lu%%)",
            (unsigned long)model->game.prestige,
            (unsigned long)(model->game.prestige * 25U));
        (void)snprintf(
            line2,
            sizeof(line2),
            "Run: %s / 1M (+%lu P)",
            run_buf,
            (unsigned long)gain);

        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 4, 20, line1);
        canvas_draw_str(canvas, 4, 29, line2);

        uint32_t fill =
            (uint32_t)((model->game.run_baked_tenths >= PRESTIGE_REQUIREMENT)
                           ? 118ULL
                           : (model->game.run_baked_tenths * 118ULL) / PRESTIGE_REQUIREMENT);
        canvas_draw_rframe(canvas, 4, 32, 120, 6, 1);
        if(fill > 0U) {
            canvas_draw_box(canvas, 5, 33, fill, 4);
        }

        if(ascend_sel) {
            canvas_draw_rbox(canvas, 4, 41, 120, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str_aligned(canvas, 64, 47, AlignCenter, AlignCenter, "ASCEND NOW");
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_rframe(canvas, 4, 41, 120, 11, 2);
            canvas_draw_str_aligned(canvas, 64, 47, AlignCenter, AlignCenter, "ASCEND NOW");
        }
    } else {
        char ver_line[44];
        (void)snprintf(ver_line, sizeof(ver_line), "version: %s", APP_VERSION);

        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 4, 19, ver_line);
        canvas_draw_str(canvas, 4, 27, "date of update:");
        canvas_draw_str(canvas, 4, 35, APP_UPDATE_DATE);
        canvas_draw_str(canvas, 4, 43, "flipper version by:");
        canvas_draw_str(canvas, 4, 51, FLIPPER_VERSION_BY);
    }

    canvas_draw_line(canvas, 0, 54, 127, 54);
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 3, 62, model->status);
}

static bool settings_input_callback(InputEvent* event, void* context) {
    CookieClickerApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->type == InputTypeRepeat && event->key != InputKeyUp && event->key != InputKeyDown) {
        return false;
    }

    if(event->key == InputKeyLeft) {
        view_dispatcher_send_custom_event(app->dispatcher, EventSettingsLeft);
        return true;
    }
    if(event->key == InputKeyRight) {
        view_dispatcher_send_custom_event(app->dispatcher, EventSettingsRight);
        return true;
    }
    if(event->key == InputKeyUp) {
        view_dispatcher_send_custom_event(app->dispatcher, EventSettingsUp);
        return true;
    }
    if(event->key == InputKeyDown) {
        view_dispatcher_send_custom_event(app->dispatcher, EventSettingsDown);
        return true;
    }
    if(event->key == InputKeyOk) {
        view_dispatcher_send_custom_event(app->dispatcher, EventSettingsOk);
        return true;
    }
    if(event->key == InputKeyBack) {
        view_dispatcher_send_custom_event(app->dispatcher, EventCloseSettings);
        return true;
    }
    return false;
}

static void update_dashboard(CookieClickerApp* app) {
    if(!app->dashboard) return;

    if(app->dashboard_bonus_was_available != app->bonus_available) {
        if(app->bonus_available) {
            if(app->dashboard_selection >= 2U) app->dashboard_selection++;
        } else if(app->dashboard_selection == 2U) {
            app->dashboard_selection = 0;
        } else if(app->dashboard_selection > 2U) {
            app->dashboard_selection--;
        }
        app->dashboard_bonus_was_available = app->bonus_available;
    }

    const uint32_t item_count = dashboard_item_count(app);
    if(app->dashboard_selection >= item_count) app->dashboard_selection = item_count - 1U;

    DashboardModel* model = view_get_model(app->dashboard);
    model->cookies_tenths = app->game.cookies_tenths;
    model->cps_tenths = cookies_per_second_tenths(app, true);
    model->prestige = app->game.prestige;
    model->bonus_remaining = app->bonus_remaining;
    model->bonus_type = app->bonus_type;
    model->bonus_available = app->bonus_available;
    model->selection = app->dashboard_selection;
    model->active_tab = app->dashboard_tab;
    model->buy_mode = app->buy_mode;
    model->click_anim = app->click_anim;
    model->cursor_orbit_phase = app->cursor_orbit_phase;
    model->game = app->game;
    view_commit_model(app->dashboard, true);
}

static void update_settings_view(CookieClickerApp* app) {
    if(!app->settings_view) return;

    const uint32_t max_rows = settings_tab_row_count(app->settings_tab);
    if(app->settings_row >= max_rows) app->settings_row = max_rows - 1U;

    SettingsModel* model = view_get_model(app->settings_view);
    model->active_tab = app->settings_tab;
    model->selected_tab = app->settings_selected_tab;
    model->tab_focus = app->settings_tab_focus;
    model->row_selection = app->settings_row;
    model->reset_armed = app->reset_armed;
    model->autosave_enabled = app->autosave_enabled;
    model->buy_mode = app->buy_mode;
    model->cps_tenths = cookies_per_second_tenths(app, true);
    model->cpc_tenths = cookies_per_click_tenths(app);
    (void)snprintf(model->status, sizeof(model->status), "%s", app->status);
    model->game = app->game;
    view_commit_model(app->settings_view, true);
}

static uint32_t checksum_bytes(const void* data, size_t length) {
    const uint8_t* bytes = data;
    uint32_t checksum = 2166136261U;
    for(size_t i = 0; i < length; ++i) {
        checksum = (checksum ^ bytes[i]) * 16777619U;
    }
    return checksum;
}

static void set_status(CookieClickerApp* app, const char* message) {
    (void)snprintf(app->status, sizeof(app->status), "%s", message);
}

static void update_achievements(CookieClickerApp* app) {
    const uint64_t total_cookies = app->game.total_baked_tenths / TENTHS_PER_COOKIE;
    const uint64_t buildings = building_total(&app->game);
    const bool earned[AchievementCount] = {
        total_cookies >= 1ULL,
        total_cookies >= 100ULL,
        total_cookies >= 1000ULL,
        total_cookies >= 10000ULL,
        total_cookies >= 1000000ULL,
        total_cookies >= 1000000000ULL,
        app->game.clicks >= 100ULL,
        app->game.clicks >= 1000ULL,
        app->game.clicks >= 10000ULL,
        buildings >= 1ULL,
        buildings >= 10ULL,
        buildings >= 50ULL,
        buildings >= 100ULL,
        buildings >= 250ULL,
        app->game.prestige >= 1U,
    };

    for(uint32_t i = 0; i < AchievementCount; ++i) {
        if(earned[i]) app->game.achievements |= (1U << i);
    }
}

static void award_cookies_tenths(CookieClickerApp* app, uint64_t amount_tenths) {
    app->game.cookies_tenths = saturating_add(app->game.cookies_tenths, amount_tenths);
    app->game.total_baked_tenths = saturating_add(app->game.total_baked_tenths, amount_tenths);
    app->game.run_baked_tenths = saturating_add(app->game.run_baked_tenths, amount_tenths);
    update_achievements(app);
}

static bool save_game(CookieClickerApp* app) {
    const FS_Error mkdir_result = storage_common_mkdir(app->storage, SAVE_DIR);
    if(mkdir_result != FSE_OK && mkdir_result != FSE_EXIST) {
        set_status(app, "Save dir missing");
        return false;
    }

    SaveData save = {0};
    save.magic = SAVE_MAGIC;
    save.version = SAVE_VERSION;
    save.saved_at = furi_hal_rtc_get_timestamp();
    save.bonus_timer = app->bonus_timer;
    save.bonus_remaining = app->bonus_remaining;
    save.bonus_type = (uint8_t)app->bonus_type;
    save.bonus_available = app->bonus_available ? 1U : 0U;
    save.autosave_enabled = app->autosave_enabled ? 1U : 0U;
    save.buy_mode = (uint8_t)app->buy_mode;
    save.game = app->game;
    save.checksum = checksum_bytes(&save, offsetof(SaveData, checksum));

    File* file = storage_file_alloc(app->storage);
    const bool opened = storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(!opened) {
        (void)storage_file_close(file);
        storage_file_free(file);
        set_status(app, "Save failed");
        return false;
    }

    const size_t written = storage_file_write(file, &save, sizeof(save));
    const bool closed = storage_file_close(file);
    storage_file_free(file);

    if(written != sizeof(save) || !closed) {
        set_status(app, "Write error");
        return false;
    }
    set_status(app, "Game saved");
    return true;
}

static bool load_game(CookieClickerApp* app) {
    FileInfo info;
    const FS_Error stat_result = storage_common_stat(app->storage, SAVE_PATH, &info);
    if(stat_result == FSE_NOT_EXIST) {
        set_status(app, "New bakery");
        return false;
    }
    if(stat_result != FSE_OK) {
        set_status(app, "Storage error");
        return false;
    }

    File* file = storage_file_alloc(app->storage);
    const bool opened = storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
    if(!opened) {
        (void)storage_file_close(file);
        storage_file_free(file);
        set_status(app, "Read failed");
        return false;
    }

    SaveData save = {0};
    const size_t bytes_read = storage_file_read(file, &save, sizeof(save));
    const bool closed = storage_file_close(file);
    storage_file_free(file);

    if(bytes_read != sizeof(save) || !closed || save.magic != SAVE_MAGIC ||
       save.version != SAVE_VERSION ||
       save.checksum != checksum_bytes(&save, offsetof(SaveData, checksum))) {
        set_status(app, "Save corrupt");
        return false;
    }

    for(uint32_t i = 0; i < BuildingCount; ++i) {
        if(save.game.buildings[i] > BUILDING_LIMIT) {
            set_status(app, "Invalid save");
            return false;
        }
    }
    if(save.game.upgrades >> UpgradeCount || save.game.achievements >> AchievementCount) {
        set_status(app, "Invalid save");
        return false;
    }

    app->game = save.game;
    app->autosave_enabled = save.autosave_enabled != 0;
    app->buy_mode = (save.buy_mode < (uint8_t)BuyModeCount) ? (BuyMode)save.buy_mode : BuyModeOne;
    app->bonus_available = save.bonus_available != 0;
    app->bonus_remaining = save.bonus_remaining;
    app->bonus_type =
        (save.bonus_type <= (uint8_t)BonusBuildingBoost) ? (BonusType)save.bonus_type : BonusNone;
    app->bonus_timer = save.bonus_timer;

    const uint32_t now = furi_hal_rtc_get_timestamp();
    uint32_t elapsed = now >= save.saved_at ? now - save.saved_at : 0;
    if(elapsed > OFFLINE_LIMIT_SECONDS) elapsed = OFFLINE_LIMIT_SECONDS;

    const uint32_t boosted_seconds =
        (app->bonus_type == BonusFrenzy && app->bonus_remaining < elapsed)
            ? app->bonus_remaining
            : (app->bonus_type == BonusFrenzy ? elapsed : 0U);
    const uint64_t base_cps_tenths = cookies_per_second_tenths(app, false);
    uint64_t offline_tenths = saturating_multiply(base_cps_tenths, elapsed - boosted_seconds);
    offline_tenths = saturating_add(
        offline_tenths,
        saturating_multiply(saturating_multiply(base_cps_tenths, 7), boosted_seconds));
    award_cookies_tenths(app, offline_tenths);

    if(app->bonus_remaining > elapsed) {
        app->bonus_remaining -= elapsed;
    } else {
        app->bonus_remaining = 0;
        app->bonus_type = BonusNone;
    }

    if(!app->bonus_available) {
        if(elapsed >= app->bonus_timer) {
            app->bonus_available = true;
            app->bonus_timer = 120U + (furi_hal_random_get() % 121U);
        } else {
            app->bonus_timer -= elapsed;
        }
    }

    if(offline_tenths > 0) {
        set_status(app, "Loaded + offline cookies");
    } else {
        set_status(app, "Game loaded");
    }
    return true;
}

static void click_cookie(CookieClickerApp* app) {
    const uint64_t click_power_tenths = cookies_per_click_tenths(app);
    award_cookies_tenths(app, click_power_tenths);
    app->game.clicks = saturating_add(app->game.clicks, 1);
    app->click_anim = 2U;
    update_achievements(app);
}

static void buy_building_count(CookieClickerApp* app, uint32_t index, uint32_t target_count) {
    if(!is_building_unlocked(&app->game, index)) {
        set_status(app, "Locked building");
        return;
    }
    if(app->game.buildings[index] >= BUILDING_LIMIT) {
        set_status(app, "Max buildings");
        return;
    }

    uint32_t bought = 0;
    while(bought < target_count && app->game.buildings[index] < BUILDING_LIMIT) {
        const uint64_t cost_tenths = building_cost_tenths(&app->game, index);
        if(app->game.cookies_tenths < cost_tenths) break;
        app->game.cookies_tenths -= cost_tenths;
        app->game.buildings[index]++;
        bought++;
    }

    if(bought == 0U) {
        set_status(app, "Not enough cookies");
        return;
    }

    update_achievements(app);
    if(bought == 1U) {
        set_status(app, "Building bought");
    } else {
        char msg[STATUS_CAPACITY];
        (void)snprintf(msg, sizeof(msg), "Bought %lux", (unsigned long)bought);
        set_status(app, msg);
    }
}

static void buy_building(CookieClickerApp* app, uint32_t index) {
    uint32_t count = 1U;
    if(app->buy_mode == BuyModeTen) count = 10U;
    else if(app->buy_mode == BuyModeMax) count = BUILDING_LIMIT;
    buy_building_count(app, index, count);
}

static void buy_max_building(CookieClickerApp* app, uint32_t index) {
    buy_building_count(app, index, BUILDING_LIMIT);
}

static void buy_upgrade(CookieClickerApp* app, uint32_t index) {
    const uint32_t bit = 1U << index;
    if(app->game.upgrades & bit) {
        set_status(app, "Already owned");
        return;
    }
    if(app->game.cookies_tenths < upgrade_info[index].cost_tenths) {
        set_status(app, "Not enough cookies");
        return;
    }

    app->game.cookies_tenths -= upgrade_info[index].cost_tenths;
    app->game.upgrades |= bit;
    set_status(app, "Upgrade bought");
}

static void claim_bonus(CookieClickerApp* app) {
    if(!app->bonus_available) {
        set_status(app, "No golden cookie");
        return;
    }

    app->bonus_available = false;
    const uint32_t roll = furi_hal_random_get() % 100U;

    if(roll < 35U) {
        app->bonus_type = BonusFrenzy;
        app->bonus_remaining = 30U;
        set_status(app, "Frenzy! 7x CpS (30s)");
    } else if(roll < 65U) {
        app->bonus_type = BonusClickFrenzy;
        app->bonus_remaining = 15U;
        set_status(app, "Click frenzy! 7x (15s)");
    } else if(roll < 85U) {
        app->bonus_type = BonusBuildingBoost;
        app->bonus_remaining = 20U;
        set_status(app, "Building boost! (20s)");
    } else {
        app->bonus_type = BonusNone;
        app->bonus_remaining = 0U;
        uint64_t reward_tenths = app->game.cookies_tenths / 7ULL;
        const uint64_t min_reward_tenths = 25ULL * TENTHS_PER_COOKIE;
        if(reward_tenths < min_reward_tenths) reward_tenths = min_reward_tenths;
        award_cookies_tenths(app, reward_tenths);
        char buf[16];
        format_compact_tenths(reward_tenths, buf, sizeof(buf));
        char msg[STATUS_CAPACITY];
        (void)snprintf(msg, sizeof(msg), "Lucky! +%s cookies", buf);
        set_status(app, msg);
    }
}

static void do_prestige(CookieClickerApp* app) {
    const uint32_t gain = pending_prestige_gain(&app->game);
    if(gain == 0U) {
        set_status(app, "Bake 1M this run first");
        return;
    }

    if(UINT32_MAX - app->game.prestige < gain) {
        app->game.prestige = UINT32_MAX;
    } else {
        app->game.prestige += gain;
    }

    app->game.cookies_tenths = 0;
    app->game.run_baked_tenths = 0;
    memset(app->game.buildings, 0, sizeof(app->game.buildings));
    app->game.upgrades = 0;
    app->bonus_available = false;
    app->bonus_remaining = 0;
    app->bonus_type = BonusNone;
    app->bonus_timer = 120U + (furi_hal_random_get() % 121U);
    update_achievements(app);
    set_status(app, "Ascended!");
    (void)save_game(app);
}

static void reset_game(CookieClickerApp* app) {
    memset(&app->game, 0, sizeof(app->game));
    app->autosave_enabled = true;
    app->buy_mode = BuyModeOne;
    app->bonus_available = false;
    app->bonus_remaining = 0;
    app->bonus_type = BonusNone;
    app->bonus_timer = 120U + (furi_hal_random_get() % 121U);
    app->reset_armed = false;
    set_status(app, "Save wiped");
    (void)save_game(app);
}

static bool custom_event_callback(void* context, uint32_t event) {
    CookieClickerApp* app = context;
    const uint32_t shop_tab_idx = dashboard_shop_tab_index(app->bonus_available);

    if(event == EventClick) {
        click_cookie(app);
    } else if(event == EventBonus) {
        claim_bonus(app);
    } else if(event == EventSwitchShopTab) {
        app->dashboard_tab = (ShopTab)((app->dashboard_tab + 1U) % ShopTabCount);
        app->dashboard_selection = shop_tab_idx;
    } else if(event == EventNavigateUp) {
        if(app->dashboard_selection == 0U) {
            app->dashboard_selection = app->bonus_available ? 2U : 1U;
        } else if(app->dashboard_selection > 0U) {
            app->dashboard_selection--;
        }
    } else if(event == EventNavigateDown) {
        const uint32_t item_count = dashboard_item_count(app);
        if(app->dashboard_selection == 0U && app->bonus_available) {
            app->dashboard_selection = 2U;
        } else if(app->bonus_available && app->dashboard_selection == 2U) {
            app->dashboard_selection = 0U;
        } else if(app->dashboard_selection + 1U < item_count) {
            app->dashboard_selection++;
        }
    } else if(event == EventNavigateLeft) {
        app->dashboard_selection = 0U;
    } else if(event == EventNavigateRight) {
        if(app->dashboard_selection == 0U && app->bonus_available) {
            app->dashboard_selection = 2U;
        } else if(app->dashboard_selection < shop_tab_idx) {
            app->dashboard_selection = shop_tab_idx;
        }
    } else if(event == EventOpenSettings) {
        app->in_settings = true;
        app->settings_tab = SettingsTabOptions;
        app->settings_selected_tab = SettingsTabOptions;
        app->settings_tab_focus = true;
        app->settings_row = 0;
        app->reset_armed = false;
        update_settings_view(app);
        view_dispatcher_switch_to_view(app->dispatcher, SettingsViewId);
    } else if(event == EventCloseSettings) {
        app->in_settings = false;
        app->settings_tab_focus = false;
        app->reset_armed = false;
        view_dispatcher_switch_to_view(app->dispatcher, DashboardViewId);
    } else if(event == EventSettingsLeft) {
        app->settings_selected_tab =
            (SettingsTab)((app->settings_selected_tab + SettingsTabCount - 1U) % SettingsTabCount);
        app->settings_tab_focus = true;
        app->reset_armed = false;
    } else if(event == EventSettingsRight) {
        app->settings_selected_tab =
            (SettingsTab)((app->settings_selected_tab + 1U) % SettingsTabCount);
        app->settings_tab_focus = true;
        app->reset_armed = false;
    } else if(event == EventSettingsUp) {
        if(app->settings_tab_focus) {
            app->settings_tab_focus = false;
            const uint32_t rows = settings_tab_row_count(app->settings_tab);
            if(app->settings_row >= rows) app->settings_row = rows - 1U;
        } else {
            if(app->settings_row == 0U) {
                app->settings_tab_focus = true;
            } else {
                app->settings_row--;
            }
        }
        app->reset_armed = false;
    } else if(event == EventSettingsDown) {
        if(app->settings_tab_focus) {
            app->settings_tab_focus = false;
            app->settings_row = 0U;
        } else {
            const uint32_t rows = settings_tab_row_count(app->settings_tab);
            if(rows > 0U) {
                app->settings_row = (app->settings_row + 1U) % rows;
            } else {
                app->settings_row = 0U;
            }
        }
        app->reset_armed = false;
    } else if(event == EventSettingsOk) {
        if(app->settings_tab_focus) {
            app->settings_tab = app->settings_selected_tab;
            app->settings_tab_focus = false;
            app->settings_row = 0U;
            app->reset_armed = false;
        } else if(app->settings_tab == SettingsTabOptions) {
            if(app->settings_row == 0U) {
                app->buy_mode = (BuyMode)(((uint32_t)app->buy_mode + 1U) % BuyModeCount);
                set_status(app, buy_mode_label(app->buy_mode));
                (void)save_game(app);
            } else if(app->settings_row == 1U) {
                app->autosave_enabled = !app->autosave_enabled;
                set_status(app, app->autosave_enabled ? "Autosave: ON" : "Autosave: OFF");
                (void)save_game(app);
            } else if(app->settings_row == 2U) {
                (void)save_game(app);
            } else {
                if(!app->reset_armed) {
                    app->reset_armed = true;
                    set_status(app, "Press OK again to wipe");
                } else {
                    reset_game(app);
                }
            }
        } else if(app->settings_tab == SettingsTabPrestige) {
            do_prestige(app);
        }
    } else if(event == EventQuit) {
        view_dispatcher_stop(app->dispatcher);
    } else if(
        event >= EventDashboardBuildingBase &&
        event < EventDashboardBuildingBase + BuildingCount) {
        buy_building(app, event - EventDashboardBuildingBase);
    } else if(
        event >= EventDashboardBuyMaxBuildingBase &&
        event < EventDashboardBuyMaxBuildingBase + BuildingCount) {
        buy_max_building(app, event - EventDashboardBuyMaxBuildingBase);
    } else if(
        event >= EventDashboardUpgradeBase &&
        event < EventDashboardUpgradeBase + UpgradeCount) {
        buy_upgrade(app, event - EventDashboardUpgradeBase);
    } else {
        return false;
    }

    update_dashboard(app);
    if(app->in_settings) update_settings_view(app);
    return true;
}

static bool navigation_event_callback(void* context) {
    CookieClickerApp* app = context;
    if(app->in_settings) {
        app->in_settings = false;
        app->settings_tab_focus = false;
        app->reset_armed = false;
        view_dispatcher_switch_to_view(app->dispatcher, DashboardViewId);
        return true;
    }
    return false;
}

static void tick_event_callback(void* context) {
    CookieClickerApp* app = context;
    award_cookies_tenths(app, cookies_per_second_tenths(app, true));

    app->cursor_orbit_phase = (uint8_t)((app->cursor_orbit_phase + 1U) % 12U);
    if(app->click_anim > 0) app->click_anim--;
    if(app->bonus_remaining > 0) {
        app->bonus_remaining--;
        if(app->bonus_remaining == 0) app->bonus_type = BonusNone;
    }
    if(app->bonus_timer > 0) {
        app->bonus_timer--;
    } else if(!app->bonus_available) {
        app->bonus_available = true;
        app->bonus_timer = 120U + (furi_hal_random_get() % 121U);
    }

    app->tick_count++;
    update_dashboard(app);
    if(app->in_settings) update_settings_view(app);
    if(app->autosave_enabled && app->tick_count % 30U == 0) {
        (void)save_game(app);
    }
}

static CookieClickerApp* app_alloc(void) {
    CookieClickerApp* app = malloc(sizeof(CookieClickerApp));
    furi_check(app);
    memset(app, 0, sizeof(*app));
    app->autosave_enabled = true;
    app->buy_mode = BuyModeOne;
    app->bonus_timer = 120U + (furi_hal_random_get() % 121U);
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    (void)load_game(app);
    app->dashboard_bonus_was_available = app->bonus_available;

    app->dashboard = view_alloc();
    view_allocate_model(app->dashboard, ViewModelTypeLocking, sizeof(DashboardModel));
    view_set_draw_callback(app->dashboard, dashboard_draw_callback);
    view_set_input_callback(app->dashboard, dashboard_input_callback);
    view_set_context(app->dashboard, app);

    app->settings_view = view_alloc();
    view_allocate_model(app->settings_view, ViewModelTypeLocking, sizeof(SettingsModel));
    view_set_draw_callback(app->settings_view, settings_draw_callback);
    view_set_input_callback(app->settings_view, settings_input_callback);
    view_set_context(app->settings_view, app);

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_add_view(app->dispatcher, DashboardViewId, app->dashboard);
    view_dispatcher_add_view(app->dispatcher, SettingsViewId, app->settings_view);
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, navigation_event_callback);
    view_dispatcher_set_tick_event_callback(app->dispatcher, tick_event_callback, 1000);

    view_dispatcher_switch_to_view(app->dispatcher, DashboardViewId);
    update_dashboard(app);
    update_settings_view(app);
    return app;
}

static void app_free(CookieClickerApp* app) {
    if(app->autosave_enabled) (void)save_game(app);
    view_dispatcher_remove_view(app->dispatcher, DashboardViewId);
    view_dispatcher_remove_view(app->dispatcher, SettingsViewId);
    view_dispatcher_free(app->dispatcher);
    view_free(app->dashboard);
    view_free(app->settings_view);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t cookie_clicker_app(void* arg) {
    UNUSED(arg);

    CookieClickerApp* app = app_alloc();
    view_dispatcher_run(app->dispatcher);
    app_free(app);
    return 0;
}