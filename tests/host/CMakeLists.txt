# This DLL is confined to the test host folder. Only the production ASI is installed.
add_library(test_hook SHARED hook.cpp)
add_library(test_reader SHARED reader.cpp)
set_target_properties(test_reader PROPERTIES PREFIX "" OUTPUT_NAME "ThePokerClub" SUFFIX ".asi")
set_target_properties(test_hook PROPERTIES OUTPUT_NAME "ScriptHookRDR2")
add_executable(table_host host.cpp fixture.asm)
target_link_libraries(table_host PRIVATE test_hook blackjack_core)
add_dependencies(table_host TheBlackjackClub test_reader)
target_include_directories(table_host PRIVATE ..)
add_test(NAME asi_integration
    COMMAND table_host "$<TARGET_FILE:TheBlackjackClub>" "${PROJECT_SOURCE_DIR}/config/TheBlackjackClub.ini"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:table_host>")
add_test(NAME asi_with_existing_reader
    COMMAND table_host "$<TARGET_FILE:TheBlackjackClub>" "${PROJECT_SOURCE_DIR}/config/TheBlackjackClub.ini"
        "$<TARGET_FILE:test_reader>"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:table_host>")
set_tests_properties(asi_integration asi_with_existing_reader PROPERTIES TIMEOUT 20)
set(skip_replays rhodes stand opening full_table arrival retry double_card bust_q69 bust_9kq bust_q5k)
foreach(mode IN ITEMS posters foreign disabled replay occupied reload no_ini upgrade ${skip_replays})
    add_test(NAME asi_${mode}
        COMMAND table_host "$<TARGET_FILE:TheBlackjackClub>" "${PROJECT_SOURCE_DIR}/config/TheBlackjackClub.ini" - ${mode}
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:table_host>")
    set_tests_properties(asi_${mode} PROPERTIES TIMEOUT 20)
endforeach()
# Run the same actions and native assertions with the shipping INI and with
# tracing explicitly enabled on a per-process copy. Neither mode edits the source.
foreach(mode IN LISTS skip_replays)
    add_test(NAME asi_${mode}_trace
        COMMAND table_host "$<TARGET_FILE:TheBlackjackClub>" "${PROJECT_SOURCE_DIR}/config/TheBlackjackClub.ini" - ${mode} --trace
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:table_host>")
    set_tests_properties(asi_${mode} PROPERTIES LABELS "player_replay")
    set_tests_properties(asi_${mode}_trace PROPERTIES TIMEOUT 20 LABELS "diagnostic_replay")
endforeach()
add_test(NAME asi_poker_posters
    COMMAND table_host "$<TARGET_FILE:TheBlackjackClub>" "${PROJECT_SOURCE_DIR}/config/TheBlackjackClub.ini"
        "$<TARGET_FILE:test_reader>" posters
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:table_host>")
set_tests_properties(asi_poker_posters PROPERTIES TIMEOUT 20)

# Optional compatibility test. Only the original, local Poker release is accepted.
# The companion never becomes a dependency or part of a package.
set(POKER_CLUB_TEST_ASI "${PROJECT_SOURCE_DIR}/../rdr2-poker-overhaul/build/Release/ThePokerClub.asi"
    CACHE FILEPATH "The Poker Club 0.12.1 for the Blackwater test")
if(EXISTS "${POKER_CLUB_TEST_ASI}")
    file(SHA256 "${POKER_CLUB_TEST_ASI}" poker_hash)
    if(poker_hash STREQUAL "9379b1b13522043710fbcac88a17a8d38a910c123c6ade8ba765c812f99bf496")
        foreach(order IN ITEMS blackjack_first poker_first)
            foreach(cache IN ITEMS stock posters)
                add_test(NAME blackwater_${order}_${cache}
                    COMMAND table_host "$<TARGET_FILE:TheBlackjackClub>" "${PROJECT_SOURCE_DIR}/config/TheBlackjackClub.ini"
                        blackwater "${POKER_CLUB_TEST_ASI}" ${order} ${cache}
                    WORKING_DIRECTORY "$<TARGET_FILE_DIR:table_host>")
                set_tests_properties(blackwater_${order}_${cache} PROPERTIES TIMEOUT 35)
            endforeach()
        endforeach()
    endif()
endif()
