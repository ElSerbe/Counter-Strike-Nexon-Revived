// ---------------------------------------------------------------- the taskbar's Info button (#153)
// CSOTaskbar::OnCommand "OpenStatisticDlg" (0x105977df) shows the main panel's page 0x12, the statistics window, and asks
// Nexon's servers for the player's record by name: offline it stayed empty. It opens the profile page (statistics in all
// and per mode, medals), like the VIP button. The jump skips both calls: the page and the search (up to the epilogue).
static const DWORD GAMEUI_STATISTIC_PAGE = 0x105977fb, GAMEUI_STATISTIC_RETURN = 0x10597834;
static DWORD g_statisticReturn;

static __declspec(naked) void StatisticStub()
{
    __asm {
        pushad
        call OnVipButton // the profile page
        popad
        jmp dword ptr [g_statisticReturn]
    }
}
