#include "ModAlwaysUnsheath.h"
#include "ScriptMgr.h"
#include "Config.h"
#include "Unit.h"
#include "Player.h"
#include "PlayerSession.h"

class AlwaysUnsheath : public PlayerScript
{
public:
    AlwaysUnsheath() : PlayerScript("AlwaysUnsheath") {}

    void OnUpdate(Player* player, uint32 p_time) override
    {
        uint32_t is_enabled = sConfigMgr->GetOption<int>("AlwaysUnsheath.Enable", 0);
        uint32_t is_hunters_only = sConfigMgr->GetOption<int>("AlwaysUnsheath.HuntersOnlyEnable", 0);

        if (!is_enabled)
            return;

        if (!player->IsInCombat())
        {
            if (player->getClass() == CLASS_HUNTER)
            {
                if (player->GetSheath() != SheathState::SHEATH_STATE_RANGED)
                {
                    player->SetSheath(SheathState::SHEATH_STATE_RANGED);
                    SendSheathStateUpdate(player->GetSession(), SheathState::SHEATH_STATE_RANGED);
                }
            }
            else
            {
                if (!is_hunters_only)
                {
                    if (player->GetSheath() != SheathState::SHEATH_STATE_MELEE)
                    {
                        player->SetSheath(SheathState::SHEATH_STATE_MELEE);
                        SendSheathStateUpdate(player->GetSession(), SheathState::SHEATH_STATE_MELEE);
                    }
                }
            }
        }
    }

    void SendSheathStateUpdate(PlayerSession* session, SheathState sheathState)
    {
        if (session)
        {
            WorldPacket data(SMSG_SET_PLAYER_DECLINED_NAMES_RESULT, 1);
            data << uint8(sheathState);
            session->SendPacket(&data);
        }
    }
};

void AddAlwaysUnsheathScripts()
{
    new AlwaysUnsheath();
}
