add_executable(WowdecompTests
    TestMain.cpp
    M2LimitsTests.cpp
    BlpPixelsTests.cpp
    ItemGeosetsTests.cpp
    BeltBuckleTests.cpp
    ServerItemRecordsTests.cpp
    SavedLoginListTests.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Source/Glue/SavedLoginList.cpp
    DigitalStoragePacketTests.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Source/Ui/DigitalStoragePacket.cpp
    AccountBankPacketTests.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Source/Ui/AccountBankPacket.cpp
    M2RigTests.cpp
    ModernWmoTests.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Source/WorldClient/ModernWmo.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Common/ComponentCore/ItemGeosets.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Common/ComponentCore/BeltBuckle.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/BLPFile/BlpPixels.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Gx/Blit.cpp
    BonePaletteRowsTests.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Gx/GxBonePaletteRows.cpp
    ParticleLayersTests.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Services/ParticleLayers.cpp
    ParticleFadeTests.cpp
    RibbonBlendTests.cpp
    RibbonCurveTests.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Services/RibbonCurve.cpp
    DepthFadeTests.cpp
    EdgeFadeTests.cpp
    TextureStagesTests.cpp
    InstanceLightsTests.cpp
    GroundConformTests.cpp
)

target_include_directories(WowdecompTests PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(WowdecompTests PRIVATE Tempest)

if (TARGET RetailCore)
    target_sources(WowdecompTests PRIVATE
        RetailConfigTests.cpp
        RetailPathTests.cpp
        DecodedCacheTests.cpp
        MemoryCacheTests.cpp
        ConvertedCacheTests.cpp
        Db2TableTests.cpp
        Db2SparseTests.cpp
        AnimationFallbacksTests.cpp
        RetailModelTests.cpp
        RetailAnimationTests.cpp
        RetailSkeletonTests.cpp
        RetailParticlesTests.cpp
        RetailRibbonsTests.cpp
        RetailShadingTests.cpp
        RetailSecondUvTests.cpp
        RetailOverlayTests.cpp
        RetailBoneWindowsTests.cpp
        RetailEdgeFadeTests.cpp
        RetailPhysicsTests.cpp
        RetailWideSkinTests.cpp
        ModelSkinsTests.cpp
        ItemSkinsTests.cpp
        RetailDisplaysTests.cpp
        RetailDisplayChoiceTests.cpp
        RetailItemDisplaysTests.cpp
        HelmFitTests.cpp
        NpcDisplayTests.cpp
        BodyMatchTests.cpp
        BakeWarpTests.cpp
        BodyMatchCacheTests.cpp
        PrefetchScheduleTests.cpp
        RetailRacesTests.cpp
        RetailBodyLookTests.cpp
        RetailCreatureLookTests.cpp
        RetailIndexTests.cpp
        RetailIndexPagingTests.cpp
        RetailIndexGoldenTests.cpp
        RetailIndexColumnTests.cpp
        BrowserMarshalTests.cpp
        StatBudgetTests.cpp
        ItemArmourTests.cpp
        ClassicStatsTests.cpp
        BuildSqlTests.cpp
        BrowserBuildTests.cpp
        DisplayAuditTests.cpp
        RetailPlayerBodyTests.cpp
        RetailPlayerLookTests.cpp
        RetailCompositeTests.cpp
        RetailPlayerSkinTests.cpp
        RetailGuildTabardTests.cpp
        WindTablesTests.cpp
    )
    target_link_libraries(WowdecompTests PRIVATE RetailCore)
    target_sources(WowdecompTests PRIVATE
        WdbcTests.cpp
        ServerDisplaysTests.cpp
        ${CMAKE_SOURCE_DIR}/Tools/RetailServerDisplays/Wdbc.cpp
        ${CMAKE_SOURCE_DIR}/Tools/RetailServerDisplays/ServerDisplays.cpp
    )
endif ()

if (TARGET RetailAssets)
    target_sources(WowdecompTests PRIVATE CascSourceTests.cpp CascSourcePlayerTests.cpp CascSourceSeedTests.cpp NpcBakeSourceTests.cpp)
    target_link_libraries(WowdecompTests PRIVATE RetailAssets)
endif ()

if (TARGET casc_static)
    target_sources(WowdecompTests PRIVATE CascRangeFetchTests.cpp)
    target_link_libraries(WowdecompTests PRIVATE casc_static ws2_32)
endif ()

add_test(NAME wowdecomp-tests COMMAND WowdecompTests)

# wxl-modern-m2's model physics and wind field (Engine/Source/Model2/ModernM2), with its own tests as they come:
# each a program of its own, made-up rigs and rows without arguments (a folder of retail models adds the corpus).
set(MODERN_M2_DIR ${CMAKE_SOURCE_DIR}/Engine/Source/Model2/ModernM2)
set(MODERN_M2_SOLVER
    ${MODERN_M2_DIR}/format/phys/Rig.cpp
    ${MODERN_M2_DIR}/physics/Solver.cpp
    ${MODERN_M2_DIR}/physics/SolverContacts.cpp
    ${MODERN_M2_DIR}/physics/SolverJoints.cpp
    ${MODERN_M2_DIR}/physics/SolverMath.cpp
    ${MODERN_M2_DIR}/physics/SolverShapes.cpp
    ${MODERN_M2_DIR}/physics/SolverStep.cpp
)
add_executable(ModernM2PhysTests ModernM2/PhysTest.cpp ${MODERN_M2_DIR}/format/phys/Rig.cpp)
add_executable(ModernM2SolverTests ModernM2/PhysicsSolverTest.cpp ${MODERN_M2_SOLVER})
add_executable(ModernM2WindFieldTests ModernM2/WindFieldTest.cpp ${MODERN_M2_DIR}/wind/Field.cpp)
# The client's side of it: a carried rig fitted as its helm was (Engine/Source/Model2/M2RigFit.cpp).
add_executable(M2RigFitTests TestMain.cpp M2RigFitTests.cpp ${MODERN_M2_DIR}/format/phys/Rig.cpp ${CMAKE_SOURCE_DIR}/Engine/Source/Model2/M2RigFit.cpp)
foreach (test ModernM2PhysTests ModernM2SolverTests ModernM2WindFieldTests M2RigFitTests)
    target_include_directories(${test} PRIVATE ${CMAKE_SOURCE_DIR})
    target_compile_features(${test} PRIVATE cxx_std_20)
    add_test(NAME ${test} COMMAND ${test})
endforeach ()

# The real ConsoleBase sources around their stubs: the CVar seams shadowed, Storm's memory and the OS answered here.
add_executable(ConsoleBaseTests
    TestMain.cpp
    ConsoleCommandLifetimeTests.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/ConsoleBase/ConsoleCommand.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/ConsoleBase/ConsoleVar.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Base/ConvertUTF.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Base/RCString.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Base/RefCount.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Storm/Source/SOption.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Storm/Source/SStr.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Storm/Source/soprintf.cpp
)

target_include_directories(ConsoleBaseTests BEFORE PRIVATE ConsoleBaseStubs)
target_include_directories(ConsoleBaseTests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/Engine/Source/Storm/Source)

add_test(NAME console-base-tests COMMAND ConsoleBaseTests)
