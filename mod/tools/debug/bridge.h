#pragma once

namespace Debug
{
enum Action { God = 1, Noclip, Give, Shelter, Mutation, Level, HurtBot, KillBot, KillAllBots };
enum Status { Active = 1, DebugEnabled = 2, GodEnabled = 4, NoclipEnabled = 8, ShelterAvailable = 16, ShelterEnabled = 32, ZombieZAvailable = 64, RosterAdmin = 128,
    HostReady = 256, DebugCvarOn = 512, BotsOnly = 1024 };

enum Option : unsigned { ShotDirection = 1, SilentDirection = 2, Overlay = 4, BotTint = 8, Head = 16, OnFire = 32, Occluded = 64, Names = 128, AnyTeam = 256, Box = 512, Health = 1024, Skeleton = 2048,
    Snap = 4096, RecoilOverride = 8192, SpreadOverride = 16384, Stream = 32768, RapidReload = 65536, StableHits = 131072,
    AutoHop = 262144, NoJumpSlow = 524288, ShelterSkillPoints = 1048576, ShelterInstantBuild = 2097152 };
struct Options { unsigned bits = 0; int fov = 15; int smooth = 3; int priority = 0; int range = 50; int color = 0; int glow = 16; };
using Configure = void (__cdecl*)(unsigned, int, int, int, int, int, int);

enum RosterKind { BotPlayer, HumanPlayer, HostPlayer };
struct Player { int slot, health, selection, kind; char name[48]; };
using ReadPlayers = int (__cdecl*)(Player*, int);

enum OverlayKind { OverlayRect, OverlayLine, OverlayText };
struct OverlayMark
{
    int kind, x, y, a, b;
    unsigned rgb;
    char text[48];
};
constexpr int OverlayCapacity = 4608;
using ReadOverlay = int (__cdecl*)(OverlayMark*, int, int*, int*);

using GetStatus = long (__cdecl*)();
using Submit = int (__cdecl*)(int action, int item);
}
