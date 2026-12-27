cmake_minimum_required(VERSION 3.8)
project(rviz_vignette_plugin)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rviz_common REQUIRED)
find_package(rviz_ogre_vendor REQUIRED)
find_package(rviz_rendering REQUIRED)
find_package(pluginlib REQUIRED)
find_package(std_msgs REQUIRED)
find_package(Qt5 REQUIRED COMPONENTS Core Widgets)

set(CMAKE_AUTOMOC ON)

add_library(rviz_vignette_plugin SHARED
  src/screen_vignette_display.cpp
  include/rviz_vignette_plugin/screen_vignette_display.hpp
)

target_compile_options(rviz_vignette_plugin PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(rviz_vignette_plugin PRIVATE QT_NO_KEYWORDS)
target_compile_definitions(rviz_vignette_plugin PUBLIC "PLUGINLIB__DISABLE_BOOST_FUNCTIONS")

target_include_directories(rviz_vignette_plugin PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

target_link_libraries(rviz_vignette_plugin PUBLIC
  rviz_ogre_vendor::OgreMain
  rviz_ogre_vendor::OgreOverlay
  Qt5::Widgets
)

ament_target_dependencies(rviz_vignette_plugin PUBLIC
  rclcpp
  rviz_common
  rviz_ogre_vendor
  rviz_rendering
  pluginlib
  std_msgs
)

pluginlib_export_plugin_description_file(rviz_common plugin_description.xml)

install(
  TARGETS rviz_vignette_plugin
  EXPORT export_${PROJECT_NAME}
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)

install(
  DIRECTORY include/
  DESTINATION include
)

ament_export_include_directories(include)
ament_export_targets(export_${PROJECT_NAME} HAS_LIBRARY_TARGET)
ament_export_dependencies(
  rclcpp
  rviz_common
  rviz_ogre_vendor
  rviz_rendering
  pluginlib
  std_msgs
)

ament_package()
