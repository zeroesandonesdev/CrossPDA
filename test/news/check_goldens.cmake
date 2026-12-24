# Runs make-goldens.js under several time zones and compares each output with
# the committed goldens. Arguments: NODE, SCRIPT, GOLDEN, OUT.
file(GLOB goldens RELATIVE ${GOLDEN} ${GOLDEN}/*.json)
foreach(zone UTC America/New_York Asia/Kolkata)
  string(MAKE_C_IDENTIFIER ${zone} dir)
  file(REMOVE_RECURSE ${OUT}/${dir})
  execute_process(COMMAND ${CMAKE_COMMAND} -E env TZ=${zone} ${NODE} ${SCRIPT} ${OUT}/${dir}
                  RESULT_VARIABLE result OUTPUT_QUIET)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "make-goldens.js failed under TZ=${zone}")
  endif()
  foreach(name ${goldens})
    execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${GOLDEN}/${name} ${OUT}/${dir}/${name}
                    RESULT_VARIABLE differ)
    if(NOT differ EQUAL 0)
      message(FATAL_ERROR "${name} differs under TZ=${zone}; re-run make-goldens.js or fix the zone dependence")
    endif()
  endforeach()
endforeach()
