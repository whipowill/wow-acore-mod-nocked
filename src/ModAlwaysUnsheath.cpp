#include "ModAlwaysUnsheath.h"
#include "ScriptMgr.h"
#include "Config.h"
#include "Unit.h"
#include "Player.h"

class AlwaysUnsheath : public PlayerScript
{
public:
    AlwaysUnsheath() : PlayerScript("AlwaysUnsheath") {}

    void OnUpdate(Player* player, uint32 p_time)
    {
        uint32_t is_enabled = sConfigMgr->GetOption<int>("AlwaysUnsheath.Enable", 0);
        uint32_t is_hunters_only = sConfigMgr->GetOption<int>("AlwaysUnsheath.HuntersOnlyEnable", 0);

        if (!is_enabled) return;

        if (!player->IsInCombat())
        {
            if (player->getClass() == CLASS_HUNTER)
            {
                player->SetSheath(2);
            }
            else
            {
                if (!is_hunters_only)
                {
                    player->SetSheath(1);
                }
            }
        }
    }
};

void AddAlwaysUnsheathScripts()
{
    new AlwaysUnsheath();
}