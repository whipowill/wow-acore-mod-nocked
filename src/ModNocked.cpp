/*
 * Nocked: hunters keep their ranged weapon drawn, and the quiver visible, out of combat.
 * Released under the GNU AGPL v3 license (see LICENSE).
 */

#include "ModNocked.h"
#include "Bag.h"
#include "ScriptMgr.h"
#include "Config.h"
#include "Unit.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Chat.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Warden.h"
#include "WardenPayloadMgr.h"
#include "World.h"
#include "WorldSession.h"
#include <algorithm>
#include <string>

// Nocked: hunters keep their ranged weapon drawn, and the quiver visible, whenever they are out of combat.
//
// Bow. The sheath state of a player only changes when the CLIENT reports a change (but see Teleports), so the
// server knows what the client last said. When it is not "ranged" and the hunter is out of combat, the server queues a Lua
// payload through Warden (the channel the AutoCast retarget uses): ToggleSheath(). The client runs it as if you pressed the
// sheath key and reports the new state; we press again until it is "ranged" (at most Nocked.MaxPresses per episode). The
// key cycles unarmed -> melee -> ranged -> unarmed, so from a reported unarmed state both presses go out in one script and
// the melee weapon is not drawn in between (Nocked.BatchPresses). Writing the state from the server instead ("silent"
// redraw) was tried at length: the client takes it only some of the time.
//
// Teleports. A hearthstone, portal or map change puts the bow away on the client WITHOUT a report, so the server would believe
// it is still drawn. That is the one place where the state is written here: it is set to unarmed, and once the player has
// arrived the presses start over as after a login. If the client did still hold the bow, the presses go around to it again.
//
// Fishing. No presses while the line is out and for Nocked.FishingMs after it, so you can cast again before the bow comes out.
//
// Quiver. The client draws the quiver on the back, where a sheathed two-handed weapon is also drawn, and the weapon wins.
// So a two-hander's VISIBLE item is blanked whenever it is not in the hand (the item itself is untouched).
//
// Ammo bag (Nocked.RequireQuiver). No quiver or ammo pouch in a bag slot, no shooting: every spell that fires a bow, gun or crossbow is refused.
//
// Needs Warden.Enabled = 1 and Warden.NumLuaChecks >= 1 (see the README).

static bool s_enabled = true;
static bool s_batch = true;
static bool s_hideTwoHander = true;
static int32 s_maxPresses = 4;
static int32 s_settleMs = 1000;     // wait this long after the client's last report before the next press (draw animation)
static int32 s_fishingMs = 4000;    // no presses until this long after the fishing line came in
static bool s_requireQuiver = false;
static bool s_debug = false;

constexpr int32 QUIVER_MESSAGE_MS = 5000;         // at most one "you need a quiver" in this time
constexpr int32 RANGED_WEAPONS = (1 << ITEM_SUBCLASS_WEAPON_BOW) | (1 << ITEM_SUBCLASS_WEAPON_GUN) | (1 << ITEM_SUBCLASS_WEAPON_CROSSBOW);
constexpr float TELEPORT_MIN_DIST = 100.0f;       // on the same map: shorter jumps (Blink, dungeon portals) have no loading screen
constexpr int32 ARRIVAL_WAIT_MS = 1500;           // after a teleport, before the first press

constexpr uint16 NOCKED_PAYLOAD_ID = 9201;        // one press; 9000-9999 is the range WardenPayloadMgr suggests; AutoCast uses 9101-9104
constexpr uint16 NOCKED_PAYLOAD_DOUBLE_ID = 9202; // two presses in one script

class NockedWorld : public WorldScript
{
public:
    NockedWorld() : WorldScript("NockedWorld") { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        s_enabled = sConfigMgr->GetOption<bool>("Nocked.Enable", true);
        s_batch = sConfigMgr->GetOption<bool>("Nocked.BatchPresses", true);
        s_hideTwoHander = sConfigMgr->GetOption<bool>("Nocked.HideTwoHander", true);
        s_maxPresses = std::max<int32>(1, sConfigMgr->GetOption<int32>("Nocked.MaxPresses", 4));
        s_settleMs = std::max<int32>(100, sConfigMgr->GetOption<int32>("Nocked.SettleMs", 1000));
        s_fishingMs = std::max<int32>(0, sConfigMgr->GetOption<int32>("Nocked.FishingMs", 4000));
        s_requireQuiver = sConfigMgr->GetOption<bool>("Nocked.RequireQuiver", false);
        s_debug = sConfigMgr->GetOption<bool>("Nocked.Debug", false);
    }
};

struct NockedState : public DataMap::Base
{
    uint8 seen = 255;            // last sheath value we looked at
    int32 sinceChange = 0;       // ms since it last changed
    int32 sincePress = 100000;   // ms since our last press
    int32 presses = 0;           // presses in this episode
    bool answered = false;       // the client has reported a state since our last press
    bool reported = false;       // the current state came from the client (not just what the server had at login)
    bool lastTwice = false;      // the last press sent was the double one
    bool batchFailed = false;    // a double press did not land on ranged: one press at a time for the rest of the session
    bool gaveUp = false;         // reported once that ranged was not reached
    std::string trail;           // states seen during the episode (debug)
    bool teleported = false;     // a long teleport has begun: start over on arrival
    int32 arrivalWait = 0;       // ms left before the first press after it
    int32 fishingWait = 0;       // ms left before the first press after fishing
    int32 quiverMessageWait = 0; // ms until "you need a quiver" may be shown again
    bool meleeHidden = false;    // the main hand's visible item is blanked
};

static void Say(Player* p, std::string const& text)
{
    if (s_debug)
        ChatHandler(p->GetSession()).SendSysMessage(("Nocked: " + text).c_str());
}

// Queue "ToggleSheath()" (or two of them in one script) for this player's client. Returns true if it was queued.
static bool QueueTogglePress(Player* p, bool twice)
{
    WorldSession* ses = p->GetSession();
    if (!ses || !sWorld->getBoolConfig(CONFIG_WARDEN_ENABLED))
        return false;
    Warden* w = ses->GetWarden();
    if (!w || !w->IsInitialized() || w->IsCheckInProgress())
        return false;
    WardenPayloadMgr* mgr = w->GetPayloadMgr();
    uint16 const id = twice ? NOCKED_PAYLOAD_DOUBLE_ID : NOCKED_PAYLOAD_ID;
    if (!mgr->GetPayloadById(id) && !mgr->RegisterPayload(twice ? "ToggleSheath() ToggleSheath()" : "ToggleSheath()", id))
        return false;
    auto const& queued = mgr->QueuedPayloads;
    if (std::find(queued.begin(), queued.end(), id) == queued.end())
        mgr->QueuePayload(id, true);
    w->ForceChecks();
    return true;
}

static void RestoreMeleeVisual(Player* p, NockedState* st)
{
    if (!st->meleeHidden)
        return;
    st->meleeHidden = false;
    p->SetVisibleItemSlot(EQUIPMENT_SLOT_MAINHAND, p->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND));
}

// A two-hander is hidden whenever it is not in the hand (any sheath state but melee).
static void UpdateMeleeVisual(Player* p, NockedState* st)
{
    Item* mh = p->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    bool const want = s_hideTwoHander && mh && mh->GetTemplate()->InventoryType == INVTYPE_2HWEAPON && p->GetSheath() != SHEATH_STATE_MELEE;
    if (!want)
    {
        RestoreMeleeVisual(p, st);
        return;
    }
    // the core redraws the slot itself when you equip something: blank it again if so
    if (!st->meleeHidden || p->GetUInt32Value(PLAYER_VISIBLE_ITEM_1_ENTRYID + EQUIPMENT_SLOT_MAINHAND * 2) != 0)
        p->SetVisibleItemSlot(EQUIPMENT_SLOT_MAINHAND, nullptr);
    st->meleeHidden = true;
}

// GetSheath() is what the client last reported, or unarmed after a teleport.
static void DriveSheath(Player* player, NockedState* st, uint32 p_time)
{
    uint8 const now = uint8(player->GetSheath());
    st->sincePress += static_cast<int32>(p_time);

    if (now != st->seen)
    {
        bool const first = st->seen == 255;   // the first reading (after login or combat) is not a fresh report
        if (!first)
            Say(player, "client reported state " + std::to_string(uint32(now)));
        st->seen = now;
        st->sinceChange = 0;
        st->answered = true;
        st->reported = !first;
        st->trail += std::to_string(uint32(now)) + " ";
        if (now == SHEATH_STATE_RANGED)
        {
            st->presses = 0;
            st->lastTwice = false;
            st->gaveUp = false;
            st->trail.clear();
        }
    }
    else
        st->sinceChange += static_cast<int32>(p_time);

    if (now == SHEATH_STATE_RANGED)
        return;

    // a quiet episode (nothing pressed for 10 s) starts over
    if (st->presses > 0 && st->sincePress > 10000 && st->sinceChange > 10000)
    {
        st->presses = 0;
        st->lastTwice = false;
        st->gaveUp = false;
    }

    if (st->presses >= s_maxPresses)
    {
        if (!st->gaveUp)
        {
            st->gaveUp = true;
            Say(player, "ranged not reached after " + std::to_string(s_maxPresses) + " presses, states seen: " + st->trail);
        }
        return;
    }

    // act on a settled report; after a press, go on once the client has answered it, and only wait 3 s if it has not
    if (st->sinceChange < s_settleMs || (st->presses > 0 && !st->answered && st->sincePress < 3000))
        return;

    // from a REPORTED unarmed state the bow is two presses away: both in one script, so the melee weapon is not drawn
    bool const twice = s_batch && !st->batchFailed && st->reported && now == SHEATH_STATE_UNARMED && st->presses == 0;
    if (!twice && st->presses > 0 && st->lastTwice)
    {
        st->batchFailed = true;
        Say(player, "double press did not land on ranged, pressing one at a time from now on");
    }

    if (QueueTogglePress(player, twice))
    {
        st->lastTwice = twice;
        st->presses += twice ? 2 : 1;
        st->sincePress = 0;
        st->answered = false;
        Say(player, "state " + std::to_string(uint32(now)) + (twice ? ", pressing the sheath key twice (" : ", pressing the sheath key (") +
            std::to_string(st->presses) + "/" + std::to_string(s_maxPresses) + ")");
    }
}

// The line is out: the player is channeling a spell that puts a bobber in the water.
static bool IsFishing(Player const* player)
{
    uint32 const spellId = player->GetUInt32Value(UNIT_CHANNEL_SPELL);
    SpellInfo const* info = spellId ? sSpellMgr->GetSpellInfo(spellId) : nullptr;
    if (!info)
        return false;
    for (SpellEffectInfo const& effect : info->Effects)
    {
        if (effect.Effect != SPELL_EFFECT_TRANS_DOOR)
            continue;
        GameObjectTemplate const* bobber = sObjectMgr->GetGameObjectTemplate(effect.MiscValue);
        if (bobber && bobber->type == GAMEOBJECT_TYPE_FISHINGNODE)
            return true;
    }
    return false;
}

// Is this hunter kept from shooting: no quiver or ammo pouch (full or empty) in any of the bag slots?
static bool LacksQuiver(Player const* player)
{
    if (!s_enabled || !s_requireQuiver || player->getClass() != CLASS_HUNTER)
        return false;
    for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (Bag const* bag = player->GetBagByPos(slot))
            if (bag->GetTemplate()->Class == ITEM_CLASS_QUIVER)
                return false;
    return true;
}

// Auto Shot, the shots and stings, Volley: what asks for a bow, gun or crossbow. Not traps, aspects, Hunter's Mark or anything for the pet.
static bool FiresWeapon(SpellInfo const* spell)
{
    return spell->EquippedItemClass == ITEM_CLASS_WEAPON && (spell->EquippedItemSubClassMask & RANGED_WEAPONS) && !spell->IsPassive();
}

static void StartOver(NockedState* st)
{
    st->presses = 0;
    st->lastTwice = false;
    st->gaveUp = false;
    st->trail.clear();
    st->seen = 255;
}

class Nocked : public PlayerScript
{
public:
    Nocked() : PlayerScript("Nocked") { }

    void OnPlayerBeforeLogout(Player* player) override
    {
        RestoreMeleeVisual(player, player->CustomData.GetDefault<NockedState>("Nocked"));
    }

    bool OnPlayerBeforeTeleport(Player* player, uint32 mapid, float x, float y, float /*z*/, float /*orientation*/, uint32 /*options*/, Unit* /*target*/) override
    {
        if (s_enabled && player->getClass() == CLASS_HUNTER && player->IsInWorld() &&
            (mapid != player->GetMapId() || player->GetExactDist2d(x, y) >= TELEPORT_MIN_DIST))
        {
            // before the new map: the client is told about the player again there, with this state
            player->SetSheath(SHEATH_STATE_UNARMED);
            player->CustomData.GetDefault<NockedState>("Nocked")->teleported = true;
        }
        return true;
    }

    void OnPlayerUpdate(Player* player, uint32 p_time) override
    {
        if (player->getClass() != CLASS_HUNTER)
            return;

        NockedState* st = player->CustomData.GetDefault<NockedState>("Nocked");
        if (!s_enabled)
        {
            RestoreMeleeVisual(player, st);     // switched off by a config reload: show a hidden two-hander again
            return;
        }

        if (st->quiverMessageWait > 0)
            st->quiverMessageWait -= static_cast<int32>(p_time);

        // the quiver was taken off while Auto Shot was on
        if (Spell const* repeating = player->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
            if (FiresWeapon(repeating->GetSpellInfo()) && LacksQuiver(player))
                player->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);

        if (player->IsBeingTeleported())
            return;
        if (st->teleported)
        {
            st->teleported = false;
            st->arrivalWait = ARRIVAL_WAIT_MS;
            player->SetSheath(SHEATH_STATE_UNARMED);    // a late report from before the loading screen does not count
            StartOver(st);
            Say(player, "teleported, drawing the bow again");
        }

        UpdateMeleeVisual(player, st);

        if (st->arrivalWait > 0)
        {
            st->arrivalWait -= static_cast<int32>(p_time);
            return;
        }

        if (IsFishing(player))
            st->fishingWait = s_fishingMs;
        else if (st->fishingWait > 0)
            st->fishingWait -= static_cast<int32>(p_time);
        if (st->fishingWait > 0)
        {
            // a new episode afterwards; "seen" stays, so a report from meanwhile still counts as one (allows the double press)
            st->presses = 0;
            st->lastTwice = false;
            st->gaveUp = false;
            return;
        }

        // swimming: the client puts the weapon away again at once, so pressing would never end
        if (!player->IsAlive() || player->IsInCombat() || player->IsMounted() || player->IsInFlight() ||
            player->HasUnitMovementFlag(MOVEMENTFLAG_SWIMMING))
        {
            StartOver(st);
            return;
        }

        // useable=false: any equipped ranged weapon counts (the "useable" variant returns null for a broken one)
        if (!player->GetWeaponForAttack(RANGED_ATTACK, false))
            return;

        DriveSheath(player, st, p_time);
    }
};

class NockedSpell : public AllSpellScript
{
public:
    NockedSpell() : AllSpellScript("NockedSpell", { ALLSPELLHOOK_ON_SPELL_CHECK_CAST }) { }

    void OnSpellCheckCast(Spell* spell, bool /*strict*/, SpellCastResult& res) override
    {
        if (!s_requireQuiver || res != SPELL_CAST_OK || !spell->GetCaster() || !FiresWeapon(spell->GetSpellInfo()))
            return;

        Player* player = spell->GetCaster()->ToPlayer();
        if (!player || !LacksQuiver(player))
            return;

        NockedState* st = player->CustomData.GetDefault<NockedState>("Nocked");
        if (st->quiverMessageWait <= 0)
        {
            st->quiverMessageWait = QUIVER_MESSAGE_MS;
            ChatHandler(player->GetSession()).SendNotification("You need a quiver or ammo pouch in a bag slot to shoot.");
        }
        res = SPELL_FAILED_DONT_REPORT;
    }
};

void AddNockedScripts()
{
    new NockedWorld();
    new NockedSpell();
    new Nocked();
}
