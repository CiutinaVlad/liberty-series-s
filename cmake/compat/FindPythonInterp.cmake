# Stand-in for CMake's removed FindPythonInterp module (policy CMP0148), for old
# dependencies (glslang, SPIRV-Tools) that still call find_package(PythonInterp 3).
# Found ahead of the built-in module via CMAKE_MODULE_PATH; wraps FindPython3.
if(PYTHON_EXECUTABLE AND EXISTS "${PYTHON_EXECUTABLE}")
    set(Python3_EXECUTABLE "${PYTHON_EXECUTABLE}")
endif()
find_package(Python3 COMPONENTS Interpreter QUIET)

if(Python3_Interpreter_FOUND)
    set(PYTHON_EXECUTABLE "${Python3_EXECUTABLE}" CACHE FILEPATH "Python interpreter")
    set(PYTHON_VERSION_STRING "${Python3_VERSION}")
    set(PYTHON_VERSION_MAJOR "${Python3_VERSION_MAJOR}")
    set(PYTHON_VERSION_MINOR "${Python3_VERSION_MINOR}")
    set(PYTHON_VERSION_PATCH "${Python3_VERSION_PATCH}")
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(PythonInterp
    REQUIRED_VARS PYTHON_EXECUTABLE
    VERSION_VAR PYTHON_VERSION_STRING)
