# Increment the persistent build counter and regenerate kytyBuildNumber.h.
set(KYTY_BUILD_NUMBER 0)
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

string(LENGTH "${KYTY_BUILD_NUMBER}" KYTY_BUILD_NUMBER_LENGTH)
while(KYTY_BUILD_NUMBER_LENGTH LESS 4)
	string(PREPEND KYTY_BUILD_NUMBER "0")
	string(LENGTH "${KYTY_BUILD_NUMBER}" KYTY_BUILD_NUMBER_LENGTH)
endwhile()

configure_file("${INPUT_FILE}" "${OUTPUT_FILE}" @ONLY)
