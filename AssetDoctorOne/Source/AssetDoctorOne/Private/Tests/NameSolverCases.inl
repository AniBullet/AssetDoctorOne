// Shared by the host tests (Tests/NameSolverTests.cpp) and the editor automation test.
// ADO_NAME_CASE(Name, Prefix, Suffix, bCompliant, SuggestedName)
// Known prefixes in both runners: S_ T_ SM_ SK_ SKEL_ M_ MI_ BP_ A_ E_   Known suffixes: _Cue _Inst

ADO_NAME_CASE("SM_Rock",        "SM_",  "",     true,  "SM_Rock")
ADO_NAME_CASE("Rock",           "SM_",  "",     false, "SM_Rock")
ADO_NAME_CASE("sm_Rock",        "SM_",  "",     false, "SM_Rock")       // wrong case
ADO_NAME_CASE("S_Rock",         "SM_",  "",     false, "SM_Rock")       // legacy Linter prefix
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
