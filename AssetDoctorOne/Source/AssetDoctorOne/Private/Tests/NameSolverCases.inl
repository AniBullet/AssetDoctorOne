// Shared by the host tests (Tests/CoreTests.cpp) and the editor automation test.
// ADO_NAME_CASE(Name, Prefix, Suffix, bCompliant, SuggestedName): affix checks only, body options off
// Known prefixes in both runners: S_ T_ SM_ SK_ SKEL_ M_ MI_ BP_ A_ E_   Known suffixes: _Cue _Inst

ADO_NAME_CASE("SM_Rock",        "SM_",  "",     true,  "SM_Rock")
ADO_NAME_CASE("Rock",           "SM_",  "",     false, "SM_Rock")
ADO_NAME_CASE("sm_Rock",        "SM_",  "",     false, "SM_Rock")       // wrong case
ADO_NAME_CASE("S_Rock",         "SM_",  "",     false, "SM_Rock")       // legacy Linter prefix
ADO_NAME_CASE("SM-Rock",        "SM_",  "",     false, "SM_Rock")       // right prefix, wrong separator
ADO_NAME_CASE("sm Rock",        "SM_",  "",     false, "SM_Rock")
ADO_NAME_CASE("Rock_SM",        "SM_",  "",     false, "SM_Rock")       // prefix written at the end
ADO_NAME_CASE("Rock_sm",        "SM_",  "",     false, "SM_Rock")
ADO_NAME_CASE("_SM",            "SM_",  "",     false, "SM__SM")        // nothing left to move: plain prepend
ADO_NAME_CASE("T_Rock",         "SM_",  "",     false, "SM_Rock")       // another type's prefix
ADO_NAME_CASE("SKEL_Hero",      "SK_",  "",     false, "SK_Hero")       // longest known prefix wins over the glued "SK"
ADO_NAME_CASE("SK_Hero",        "SKEL_","",     false, "SKEL_Hero")
ADO_NAME_CASE("M_Wall",         "MI_",  "",     false, "MI_Wall")
ADO_NAME_CASE("m_wall_inst",    "MI_",  "",     false, "MI_wall_inst")  // known prefix in the wrong case
ADO_NAME_CASE("MI_Wall",        "M_",   "",     false, "M_Wall")
ADO_NAME_CASE("SMRock",         "SM_",  "",     false, "SM_Rock")       // glued prefix
ADO_NAME_CASE("EWeaponType",    "E_",   "",     false, "E_WeaponType")
ADO_NAME_CASE("EnemyType",      "E_",   "",     false, "E_EnemyType")   // not a glued prefix
ADO_NAME_CASE("SMALLRock",      "SM_",  "",     false, "SM_SMALLRock")
ADO_NAME_CASE("Rock_01",        "SM_",  "",     false, "SM_Rock_01")    // Linter used to chop short heads, we do not
ADO_NAME_CASE("My_Mesh",        "SM_",  "",     false, "SM_My_Mesh")
ADO_NAME_CASE("SM_",            "SK_",  "",     false, "SK_SM_")        // never strip down to an empty name
ADO_NAME_CASE("A_Shot_Cue",     "A_",   "_Cue", true,  "A_Shot_Cue")
ADO_NAME_CASE("Shot",           "A_",   "_Cue", false, "A_Shot_Cue")
ADO_NAME_CASE("A_Shot",         "A_",   "_Cue", false, "A_Shot_Cue")
ADO_NAME_CASE("A_Shot_cue",     "A_",   "_Cue", false, "A_Shot_Cue")
ADO_NAME_CASE("A_Shot_Inst",    "A_",   "_Cue", false, "A_Shot_Cue")    // swap a known suffix
ADO_NAME_CASE("Shot_Cue",       "A_",   "_Cue", false, "A_Shot_Cue")
ADO_NAME_CASE("Anything",       "",     "",     true,  "Anything")      // empty rule = explicitly exempt
ADO_NAME_CASE("MySound",        "",     "_SC",  false, "MySound_SC")

// Body checks, both options on. ADO_BODY_CASE(Name, Prefix, Suffix, SuggestedName); compliant when the name is unchanged.
ADO_BODY_CASE("SM_Rock_Mossy_01", "SM_", "",     "SM_Rock_Mossy_01")
ADO_BODY_CASE("SM_rock_mossy",    "SM_", "",     "SM_Rock_Mossy")
ADO_BODY_CASE("m_wall_inst",      "MI_", "",     "MI_Wall_Inst")     // prefix fix and body fix together
ADO_BODY_CASE("rock",             "SM_", "",     "SM_Rock")
ADO_BODY_CASE("SM_Rock-01",       "SM_", "",     "SM_Rock_01")
ADO_BODY_CASE("SM_Rock - big+v2", "SM_", "",     "SM_Rock_Big_V2")
ADO_BODY_CASE("SM__Rock__01_",    "SM_", "",     "SM_Rock_01")
ADO_BODY_CASE("SM_rockWall",      "SM_", "",     "SM_RockWall")      // inner capitals are kept
ADO_BODY_CASE("SM_ROCK",          "SM_", "",     "SM_ROCK")          // never lowercases
ADO_BODY_CASE("T_Rock_d",         "T_",  "",     "T_Rock_D")
ADO_BODY_CASE("SM_01_rock",       "SM_", "",     "SM_01_Rock")
ADO_BODY_CASE("A_gun shot",       "A_",  "_Cue", "A_Gun_Shot_Cue")
ADO_BODY_CASE("A_shot_Cue",       "A_",  "_Cue", "A_Shot_Cue")
ADO_BODY_CASE("testMap",          "",    "",     "TestMap")          // no affix rule, body still checked
ADO_BODY_CASE("SM_---",           "SM_", "",     "SM_---")           // nothing usable left: leave it alone
ADO_BODY_CASE("SM_",              "SM_", "",     "SM_")
ADO_BODY_CASE("SM_\u77f3\u5934_big", "SM_", "",  "SM_\u77f3\u5934_Big") // non-ASCII is left as is
