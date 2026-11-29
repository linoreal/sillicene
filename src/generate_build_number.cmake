# Regenerate kytyBuildNumber.h from the persistent counter or an explicit override.
#
# Local builds increment _Build/<dir>/build_number.txt. CI builds have no
# persistent counter, so the workflow passes KYTY_BUILD_NUMBER_OVERRIDE with its
# run number; that value is used as-is and the counter file is left untouched.
set(KYTY_BUILD_NUMBER 0)
if(DEFINED KYTY_BUILD_NUMBER_OVERRIDE AND NOT KYTY_BUILD_NUMBER_OVERRIDE STREQUAL "")
	if(NOT KYTY_BUILD_NUMBER_OVERRIDE MATCHES "^[0-9]+$")
		message(FATAL_ERROR "KYTY_BUILD_NUMBER must be numeric, got '${KYTY_BUILD_NUMBER_OVERRIDE}'")
	endif()
	set(KYTY_BUILD_NUMBER "${KYTY_BUILD_NUMBER_OVERRIDE}")
else()
	if(EXISTS "${COUNTER_FILE}")
		file(READ "${COUNTER_FILE}" KYTY_BUILD_NUMBER)
		string(STRIP "${KYTY_BUILD_NUMBER}" KYTY_BUILD_NUMBER)
	endif()

	if(NOT KYTY_BUILD_NUMBER MATCHES "^[0-9]+$")
		set(KYTY_BUILD_NUMBER 0)
	else()
		# "^0+" rather than "^0*": an empty match makes CMake 4 fail the whole build.
		string(REGEX REPLACE "^0+" "" KYTY_BUILD_NUMBER "${KYTY_BUILD_NUMBER}")
		if(KYTY_BUILD_NUMBER STREQUAL "")
			set(KYTY_BUILD_NUMBER 0)
		endif()
	endif()

	math(EXPR KYTY_BUILD_NUMBER "${KYTY_BUILD_NUMBER} + 1")
	file(WRITE "${COUNTER_FILE}" "${KYTY_BUILD_NUMBER}")
endif()

string(LENGTH "${KYTY_BUILD_NUMBER}" KYTY_BUILD_NUMBER_LENGTH)
while(KYTY_BUILD_NUMBER_LENGTH LESS 4)
	string(PREPEND KYTY_BUILD_NUMBER "0")
	string(LENGTH "${KYTY_BUILD_NUMBER}" KYTY_BUILD_NUMBER_LENGTH)
endwhile()

configure_file("${INPUT_FILE}" "${OUTPUT_FILE}" @ONLY)
