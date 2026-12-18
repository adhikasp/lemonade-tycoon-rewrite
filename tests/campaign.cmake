# The test owns only this temporary child of the CMake build directory.
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env
    SDL_VIDEODRIVER=dummy "LT_DATA_DIR=${TEST_DIR}/saves" "LT_ASSETS=${ASSETS}"
    "${GAME}" --playtest "${TEST_DIR}/shots"
    RESULT_VARIABLE code OUTPUT_VARIABLE ledger ERROR_VARIABLE errors TIMEOUT 45)
file(WRITE "${TEST_DIR}/ledger.log" "${ledger}${errors}")
if(NOT code EQUAL 0 OR NOT ledger MATCHES "day=31 cash=110.16" OR
   NOT ledger MATCHES "save/load roundtrip: ok=1" OR
   NOT ledger MATCHES "bankruptcy test: screen=6 cash=-9.99" OR errors MATCHES "\\[day\\]")
  message(FATAL_ERROR "SDL campaign regressed (exit ${code}); see ${TEST_DIR}/ledger.log")
endif()
file(GLOB shots "${TEST_DIR}/shots/*.bmp")
list(LENGTH shots count)
if(NOT count EQUAL 27)
  message(FATAL_ERROR "Expected 27 screenshots, got ${count}")
endif()
file(SHA256 "${TEST_DIR}/saves/slot2.sav" actual)
file(SHA256 "${GOLDEN_SAVE}" expected)
if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "SDL campaign save differs from the original C++17 save")
endif()
