function(add_ffmpeg_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ffmpeg_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

add_ffmpeg_test(test_core_utils test_core_utils.cpp)
add_ffmpeg_test(test_media test_media.cpp)
