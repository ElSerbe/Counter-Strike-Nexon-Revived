// (made from the game's own code: the guns whose right button does something of their own, by the name of their class in mp.dll,
// with those that share it. Left out: scopes, silencers, bursts, deploying, the Studio's tools)
static const struct { char kind; float range; const char* classes; } BK_GUNS[] = {
    { 'S', 0, 
        "C19S1InfinityEx2 CASUSAS12 CAUGEX CAccelerator CAlterationAmmoGun CBGlock18 CBisonFox CBloodHunter CBloodHunterZhc CBuffFiveSeven "
        "CBurstDischarge CBurstDischarge1 CBurstDischarge4 CBurstDischarge6 CBurstDischargeAdv CBurstDischargeEx CCannonEx CCannonExGold CCharger5 "
        "CCharger7 CClaymore CCoinDart CCrow1 CDesperado CDivineTitan CDivineTitanEx CFireCracker CFrostbite CGatlingEX CGilboaEx CGilboaExW "
        "CGnomePistol2 CGnomePistol3 CGnomePistol4 CGnomePistol5 CGnomePistol6 CGungnir CGungnirEX CHK121EX CHaloGun CHaloGunEX CHuntBow CHuntGrenade "
        "CHuntGrenade1 CHuntGrenade2 CHuntGrenade3 CHuntGrenade4 CHuntGrenade6 CINFINITY CINFINITYEX1 CINFINITYEX1Zhc CINFINITYEX2 CINFINITYEX2DESERT "
        "CINFINITYEX2Zhc CINFINITYZhc CJetGun CJetGunEx CJetGunZf CJumpSpirit CLaserFist CLaserFistEx CLaserMinigun CLightningAR CLinkAttackSG "
        "CM134hero CM3DRAGONEX CM3Dragon CM3DragonM CM95Tiger CM95TigerM CMGSM CMGSM17th CMagicMG CMonkeyWPNSet2 COzWpnSet2 CPatrolDrone CRailGun "
        "CRestrictionPistol CReviveGun CRocketPistol CSBMine CSGDrill CSGDrillEX CSGDrillGold CSGDrillVortex CSGDrillZhc CSGMissile CSGMissileM "
        "CSGMissileex CSPSMG CSkull1 CSkull1Zhc CSpearGun CSpearGunM CSpearGunZhc CSpeargunEX CSpeargunEX17th CThanatos3 CThanatos5 CThanatos5Zhc "
        "CThanatos7 CThanatos7Zhc CThunderPistol CVoidPistol CVoidPistolEx CVulcanus7 CVulcanus7Zhc CWingGun CWingGunEx CWolfPack CWonderCannon "
        "CWonderCannonEx CY20S2ScarD@Y20S2_D CY21S1JetGunMA CY21S1JetGunMB CY21S1JetGunMC CY21S1JetGunMD CY21S2GatlingEX CY21S2SFPistol "
        "CY21S3CannonExMB CY21S3CannonExMC CY21S3CannonExMD CY22S1WaterPistolMA CY22S3BuffFiveseven CY23S1SFSMG CY24S1Crow1 CY24S3P90 CY25S2HK121 "
        "CY25S3SFLaser CY26S1M32 " },
    { 'S', 600, 
        "CAnniv24GunKata CBalrog11 CBalrog11B CBalrog11Zhc CCannon CCannonM CCannonMZhc CCannonZhc CGuillotineEx CGunKata CGunKataM CGunKataZhc "
        "CLasersg CPianoGun CPianoGunEX CQBarrel CSPSG CTBarrel CTBarrelZhc " },
    { 'S', 220, 
        "CAirBurster CAirBursterZhc CBackFlipHG1 CBackFlipHG2 CBackFlipHG3 CSPMG CY19S2SPMG " },
    { 'S', 110, 
        "CChainsaw CChainsawEX CChainsawM CChainsawMZhc CChainsawZhc CHeroChainsaw CM16A1EP CM249EP CRockBreaker CSkull8 CSkull8Zhc CThrowingKnife "
        "CThrowingKnifeEx CThrowingKnifeEx2 " },
    { 'R', 0, 
        "CIgniteMG CJanus1 CJanus11 CJanus11Zhc CJanus1Zhc CJanus3 CJanus3Zhc CJanus7 CJanus7Xmas CJanus7Zhc CJanusMK5 CJanusMK5Zhc CLightningMG36 "
        "CLightningSMG CSatelliteMG4 CSatelliteMG5 CSatelliteMGEx CThanatos1 CThanatos11 CThanatos11Zhc CTransformGun CTransformGunAdv CTransformGunEx "
        "CY21S4JanusA CY21S4JanusB CY21S4JanusC CY21S4JanusD CY22S3Janus7 CY23s2BuffAUG CY24S2Usas12 CY25S4UTS15 ChainMG " },
    { 'T', 0, 
        "CBalrog1 CBalrog1B CBalrog1Zhc CBeamGun CBeamGunLe CBlockAR CBlockAS CBlockMG CBlockSMG CBuffNG7 CDualUzi CDualUziW CKronos1 CKronos3 "
        "CKronos5 CKronos7 CLockOnGun COICW COICWZhc CSFMG CSFMGZhc CSVDEX CShiftExpAR CSkull2 CVulcanus1 CVulcanus11 CVulcanus11Zhc CVulcanus1Zhc "
        "CY21S2LockOnGunMA CY21S2LockOnGunMB CY21S2LockOnGunMC CY21S2LockOnGunMD CY23S1SFMG CY23S3BuffM249 CY24S1LaserMinigun CY24S2Skull2 "
        "CY25S2Vulcanus1 PlasmaGunExC@Y20S3_C PlasmaGunExD@Y20S3_D " },
    { 'H', 0, 
        "CBow CBowW CRailCannon CY19S4RailCannon@Y19S4_1 CY20S1Bow@Y20S1_2 " },
};
