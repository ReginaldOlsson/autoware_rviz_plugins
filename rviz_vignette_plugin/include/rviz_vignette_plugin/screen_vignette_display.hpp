#ifndef RVIZ_VIGNETTE_PLUGIN__SCREEN_VIGNETTE_DISPLAY_HPP_
#define RVIZ_VIGNETTE_PLUGIN__SCREEN_VIGNETTE_DISPLAY_HPP_

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <OgreMaterial.h>
#include <OgreTexture.h>
#include <Overlay/OgreOverlay.h>
#include <Overlay/OgrePanelOverlayElement.h>

#include <rviz_common/properties/bool_property.hpp>
#include <rviz_common/properties/float_property.hpp>
#include <rviz_common/ros_topic_display.hpp>
#include <std_msgs/msg/color_rgba.hpp>

namespace rviz_vignette_plugin
{

class ScreenVignetteDisplay : public rviz_common::RosTopicDisplay<std_msgs::msg::ColorRGBA>
{
  Q_OBJECT

public:
  ScreenVignetteDisplay();
  ~ScreenVignetteDisplay() override;

  void onInitialize() override;
  void onEnable() override;
  void onDisable() override;
  void update(float wall_dt, float ros_dt) override;

protected:
  void processMessage(const std_msgs::msg::ColorRGBA::ConstSharedPtr msg) override;

private Q_SLOTS:
  void updateCornerPower();

private:
  void createProceduralVignetteTexture();
  void computeBaseAlphaMask();
  void createOverlay();
  void applyColorAndAlpha(float r, float g, float b, float alpha);

  static constexpr uint32_t kTextureSize = 128;

  Ogre::Overlay * overlay_{nullptr};
  Ogre::PanelOverlayElement * panel_{nullptr};
  Ogre::MaterialPtr material_;
  Ogre::TexturePtr texture_;

  // Precomputed radial alpha falloff mask in [0, 1]
  std::vector<float> base_alpha_mask_;
  bool mask_dirty_{true};

  // Cached last uploaded values to avoid redundant GPU uploads
  float last_rendered_r_{-1.0f};
  float last_rendered_g_{-1.0f};
  float last_rendered_b_{-1.0f};
  float last_rendered_alpha_{-1.0f};

  // Own monotonic timer (RViz2 passes wall_dt in nanoseconds, not seconds)
  std::chrono::steady_clock::time_point last_update_time_;
  bool has_last_update_time_{false};

  // State variables for continuous & flash effects
  std::mutex state_mutex_;
  float current_r_{1.0f};
  float current_g_{0.0f};
  float current_b_{0.0f};
  float current_alpha_{0.0f};
  float target_alpha_{0.0f};
  bool just_triggered_{false};

  // RViz Properties
  rviz_common::properties::BoolProperty * flash_mode_property_{nullptr};
  rviz_common::properties::FloatProperty * fade_speed_property_{nullptr};
  rviz_common::properties::FloatProperty * corner_power_property_{nullptr};
  rviz_common::properties::FloatProperty * max_opacity_property_{nullptr};
};

}  // namespace rviz_vignette_plugin

#endif  // RVIZ_VIGNETTE_PLUGIN__SCREEN_VIGNETTE_DISPLAY_HPP_
