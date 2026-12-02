# Applies the patches in PATCH_DIR (*.patch, in name order) to the git checkout in TARGET_DIR.
#
# Idempotent: a patch that is already applied is skipped, so it is safe to run on every configure and build.
# A patch that neither applies nor is applied (e.g. after updating the submodule) stops with an error
# instead of silently building the unpatched library.
#
# Usage: cmake -DGIT_EXECUTABLE=git -DPATCH_DIR=<dir> -DTARGET_DIR=<dir> -P apply_patches.cmake
#        or include() it with the same variables set.

foreach(var GIT_EXECUTABLE PATCH_DIR TARGET_DIR)
  if(NOT ${var})
    message(FATAL_ERROR "apply_patches.cmake: ${var} is not set")
  endif()
endforeach()

file(GLOB patches "${PATCH_DIR}/*.patch")
list(SORT patches)

foreach(patch IN LISTS patches)
  get_filename_component(patch_name "${patch}" NAME)

  # Already applied: the reverse applies cleanly
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${patch}"
    WORKING_DIRECTORY "${TARGET_DIR}"
    RESULT_VARIABLE already_applied
    OUTPUT_QUIET ERROR_QUIET)
  if(already_applied EQUAL 0)
    continue()
  endif()

  execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply "${patch}"
    WORKING_DIRECTORY "${TARGET_DIR}"
    RESULT_VARIABLE apply_result
    ERROR_VARIABLE apply_error)
  if(NOT apply_result EQUAL 0)
    message(FATAL_ERROR
      "Patch ${patch_name} does not apply to ${TARGET_DIR}:\n${apply_error}\n"
      "If the library was updated, check whether upstream already contains the change (then delete the patch), "
      "otherwise regenerate the patch against the new version.")
  endif()
  message(STATUS "Applied ${patch_name} to ${TARGET_DIR}")
endforeach()
