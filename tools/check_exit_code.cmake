# Runs a script from the command line and checks the exit code of the process (the ctest target "script_exit_code"):
#
#   cmake -DPROGRAM=<phonometrica> -DSCRIPT=<script.phon> -DEXPECTED=<code> -P tools/check_exit_code.cmake
#
# The script receives the arguments alpha, "two words" and the expected code (see test/sound/test_script_arguments.phon).
execute_process(COMMAND "${PROGRAM}" -r "${SCRIPT}" alpha "two words" ${EXPECTED}
                RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE errors)
if(NOT code EQUAL EXPECTED)
    message(FATAL_ERROR "exit code ${code}, expected ${EXPECTED}\n${output}\n${errors}")
endif()
message(STATUS "exit code ${code}, as expected")
