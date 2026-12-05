add_executable(WowdecompTests
    TestMain.cpp
    M2LimitsTests.cpp
    BlpPixelsTests.cpp
    ItemGeosetsTests.cpp
    BeltBuckleTests.cpp
    ServerItemRecordsTests.cpp
    SavedLoginListTests.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Source/Glue/SavedLoginList.cpp
    ModernWmoTests.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Source/WorldClient/ModernWmo.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Common/ComponentCore/ItemGeosets.cpp
    ${CMAKE_SOURCE_DIR}/WoW/Common/ComponentCore/BeltBuckle.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/BLPFile/BlpPixels.cpp
    ${CMAKE_SOURCE_DIR}/Engine/Source/Gx/Blit.cpp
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
