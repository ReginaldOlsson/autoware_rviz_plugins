#include "rviz_vignette_plugin/screen_vignette_display.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <OgreHardwarePixelBuffer.h>
#include <OgreMaterialManager.h>
#include <OgreTechnique.h>
#include <OgreTextureManager.h>
#include <Overlay/OgreOverlayManager.h>
#include <pluginlib/class_list_macros.hpp>
#include <rviz_rendering/render_system.hpp>

namespace rviz_vignette_plugin
{

ScreenVignetteDisplay::ScreenVignetteDisplay()
{
  flash_mode_property_ = new rviz_common::properties::BoolProperty(
    "Flash Mode (Quick Fade)", true,
    "True: flashes briefly and fades away on message (Hit Indicator). "
    "False: holds target alpha continuously (State Indicator).",
    this);

  fade_speed_property_ = new rviz_common::properties::FloatProperty(
    "Fade Speed", 6.0f,
    "Higher values fade the corner glow out faster.",
    this);
  fade_speed_property_->setMin(0.5f);
  fade_speed_property_->setMax(30.0f);

  corner_power_property_ = new rviz_common::properties::FloatProperty(
    "Corner Concentration", 3.0f,
    "Exponent controlling how tightly color hugs the corners vs center.",
    this, SLOT(updateCornerPower()));
  corner_power_property_->setMin(1.0f);
  corner_power_property_->setMax(8.0f);

  max_opacity_property_ = new rviz_common::properties::FloatProperty(
    "Max Opacity", 0.85f,
    "Peak alpha multiplier in the extreme corners.",
    this);
  max_opacity_property_->setMin(0.0f);
  max_opacity_property_->setMax(1.0f);
}

ScreenVignetteDisplay::~ScreenVignetteDisplay()
{
  if (auto * overlay_mgr = Ogre::OverlayManager::getSingletonPtr()) {
    if (overlay_ && panel_) {
      overlay_->remove2D(panel_);
    }
    if (panel_) {
      overlay_mgr->destroyOverlayElement(panel_);
      panel_ = nullptr;
    }
    if (overlay_) {
      overlay_mgr->destroy(overlay_);
      overlay_ = nullptr;
    }
  }
  if (material_) {
    if (auto * mat_mgr = Ogre::MaterialManager::getSingletonPtr()) {
      mat_mgr->remove(material_->getHandle());
    }
    material_.reset();
  }
  if (texture_) {
    if (auto * tex_mgr = Ogre::TextureManager::getSingletonPtr()) {
      tex_mgr->remove(texture_->getHandle());
    }
    texture_.reset();
  }
}

void ScreenVignetteDisplay::onInitialize()
{
  RTDClass::onInitialize();

  // Required in Ogre >= 1.9 so the SceneManager actually renders Overlays
  rviz_rendering::RenderSystem::get()->prepareOverlays(scene_manager_);

  computeBaseAlphaMask();
  createProceduralVignetteTexture();
  createOverlay();
  applyColorAndAlpha(1.0f, 0.0f, 0.0f, 0.0f);
}

void ScreenVignetteDisplay::onEnable()
{
  RTDClass::onEnable();
  has_last_update_time_ = false;
  if (overlay_) {
    overlay_->show();
  }
}

void ScreenVignetteDisplay::onDisable()
{
  if (overlay_) {
    overlay_->hide();
  }
  float r = 1.0f;
  float g = 0.0f;
  float b = 0.0f;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    current_alpha_ = 0.0f;
    target_alpha_ = 0.0f;
    just_triggered_ = false;
    r = current_r_;
    g = current_g_;
    b = current_b_;
  }
  has_last_update_time_ = false;
  applyColorAndAlpha(r, g, b, 0.0f);
  RTDClass::onDisable();
}

void ScreenVignetteDisplay::computeBaseAlphaMask()
{
  const float power = corner_power_property_->getFloat();
  base_alpha_mask_.resize(kTextureSize * kTextureSize);

  const float inv_max_coord = 1.0f / static_cast<float>(kTextureSize - 1);
  const float inv_sqrt2 = 1.0f / std::sqrt(2.0f);

  for (uint32_t y = 0; y < kTextureSize; ++y) {
    float ny = static_cast<float>(y) * inv_max_coord * 2.0f - 1.0f;
    for (uint32_t x = 0; x < kTextureSize; ++x) {
      float nx = static_cast<float>(x) * inv_max_coord * 2.0f - 1.0f;

      // Distance from center: 0 at center, 1/sqrt(2) at edge midpoints, 1.0 at corners
      float dist = std::clamp(std::sqrt(nx * nx + ny * ny) * inv_sqrt2, 0.0f, 1.0f);
      base_alpha_mask_[y * kTextureSize + x] = std::pow(dist, power);
    }
  }
  mask_dirty_ = true;
}

void ScreenVignetteDisplay::createProceduralVignetteTexture()
{
  static int instance_id = 0;
  std::string tex_name = "VignetteProceduralTex_" + std::to_string(instance_id++);

  texture_ = Ogre::TextureManager::getSingleton().createManual(
    tex_name,
    Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME,
    Ogre::TEX_TYPE_2D,
    kTextureSize, kTextureSize,
    0,
    Ogre::PF_A8R8G8B8,
    Ogre::TU_DYNAMIC_WRITE_ONLY_DISCARDABLE);
}

void ScreenVignetteDisplay::updateCornerPower()
{
  computeBaseAlphaMask();
  if (isEnabled() && texture_) {
    float r = 1.0f;
    float g = 0.0f;
    float b = 0.0f;
    float alpha = 0.0f;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      r = current_r_;
      g = current_g_;
      b = current_b_;
      alpha = current_alpha_;
    }
    applyColorAndAlpha(r, g, b, alpha);
    queueRender();
  }
}

void ScreenVignetteDisplay::createOverlay()
{
  static int overlay_id = 0;
  std::string suffix = std::to_string(overlay_id++);

  material_ = Ogre::MaterialManager::getSingleton().create(
    "VignetteMat_" + suffix,
    Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);

  Ogre::Pass * pass = material_->getTechnique(0)->getPass(0);
  pass->setLightingEnabled(false);
  pass->setDepthCheckEnabled(false);
  pass->setDepthWriteEnabled(false);
  pass->setSceneBlending(Ogre::SBT_TRANSPARENT_ALPHA);

  Ogre::TextureUnitState * tus = pass->createTextureUnitState(texture_->getName());
  tus->setTextureAddressingMode(Ogre::TextureUnitState::TAM_CLAMP);
  tus->setTextureFiltering(Ogre::TFO_BILINEAR);

  auto & overlay_mgr = Ogre::OverlayManager::getSingleton();
  panel_ = static_cast<Ogre::PanelOverlayElement *>(
    overlay_mgr.createOverlayElement("Panel", "VignettePanel_" + suffix));
  panel_->setMetricsMode(Ogre::GMM_RELATIVE);
  panel_->setHorizontalAlignment(Ogre::GHA_LEFT);
  panel_->setVerticalAlignment(Ogre::GVA_TOP);
  panel_->setPosition(0.0f, 0.0f);
  panel_->setDimensions(1.0f, 1.0f);
  panel_->setTransparent(false);
  panel_->setMaterialName(material_->getName());

  overlay_ = overlay_mgr.create("VignetteOverlay_" + suffix);
  overlay_->add2D(panel_);
  overlay_->setZOrder(500);  // Render on top of 3D viewport elements
}

void ScreenVignetteDisplay::applyColorAndAlpha(float r, float g, float b, float alpha)
{
  if (!texture_ || !overlay_) {
    return;
  }

  const float final_alpha = std::clamp(alpha * max_opacity_property_->getFloat(), 0.0f, 1.0f);

  if (final_alpha <= 0.001f) {
    if (overlay_->isVisible()) {
      overlay_->hide();
    }
    last_rendered_alpha_ = 0.0f;
    return;
  }

  if (isEnabled() && !overlay_->isVisible()) {
    overlay_->show();
  }

  const bool unchanged =
    !mask_dirty_ &&
    std::abs(r - last_rendered_r_) < 1e-4f &&
    std::abs(g - last_rendered_g_) < 1e-4f &&
    std::abs(b - last_rendered_b_) < 1e-4f &&
    std::abs(final_alpha - last_rendered_alpha_) < 1e-4f;

  if (unchanged) {
    return;
  }

  const auto r_byte = static_cast<uint8_t>(std::round(std::clamp(r, 0.0f, 1.0f) * 255.0f));
  const auto g_byte = static_cast<uint8_t>(std::round(std::clamp(g, 0.0f, 1.0f) * 255.0f));
  const auto b_byte = static_cast<uint8_t>(std::round(std::clamp(b, 0.0f, 1.0f) * 255.0f));

  Ogre::HardwarePixelBufferSharedPtr buffer = texture_->getBuffer();
  buffer->lock(Ogre::HardwareBuffer::HBL_DISCARD);
  const Ogre::PixelBox & pb = buffer->getCurrentLock();
  auto * data = static_cast<uint8_t *>(pb.data);

  for (uint32_t y = 0; y < kTextureSize; ++y) {
    const float * mask_row = &base_alpha_mask_[y * kTextureSize];
    uint8_t * dst_row = data + y * pb.rowPitch * 4;
    for (uint32_t x = 0; x < kTextureSize; ++x) {
      const auto a_byte = static_cast<uint8_t>(
        std::round(mask_row[x] * final_alpha * 255.0f));
      const size_t offset = x * 4;
      dst_row[offset + 0] = b_byte;
      dst_row[offset + 1] = g_byte;
      dst_row[offset + 2] = r_byte;
      dst_row[offset + 3] = a_byte;
    }
  }

  buffer->unlock();

  last_rendered_r_ = r;
  last_rendered_g_ = g;
  last_rendered_b_ = b;
  last_rendered_alpha_ = final_alpha;
  mask_dirty_ = false;
}

void ScreenVignetteDisplay::processMessage(const std_msgs::msg::ColorRGBA::ConstSharedPtr msg)
{
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    current_r_ = std::clamp(msg->r, 0.0f, 1.0f);
    current_g_ = std::clamp(msg->g, 0.0f, 1.0f);
    current_b_ = std::clamp(msg->b, 0.0f, 1.0f);
    const float incoming_alpha = std::clamp(msg->a, 0.0f, 1.0f);

    if (flash_mode_property_->getBool()) {
      // Hit-Flash mode: spike immediately, update() will decay it quickly
      current_alpha_ = incoming_alpha;
      just_triggered_ = true;
    } else {
      // Continuous mode: set target alpha to lerp toward
      target_alpha_ = incoming_alpha;
    }
  }

  queueRender();
}

void ScreenVignetteDisplay::update(float /*wall_dt*/, float /*ros_dt*/)
{
  if (!isEnabled() || !overlay_) {
    return;
  }

  const auto now = std::chrono::steady_clock::now();
  float dt_sec = 0.0f;
  if (has_last_update_time_) {
    dt_sec = std::chrono::duration<float>(now - last_update_time_).count();
    dt_sec = std::clamp(dt_sec, 0.0f, 0.25f);
  }
  last_update_time_ = now;
  has_last_update_time_ = true;

  const float speed = fade_speed_property_->getFloat();
  const bool flash_mode = flash_mode_property_->getBool();

  float r = 1.0f;
  float g = 0.0f;
  float b = 0.0f;
  float alpha = 0.0f;
  bool keep_rendering = false;

  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (flash_mode) {
      if (just_triggered_) {
        // Render at peak intensity for the first frame before decaying
        just_triggered_ = false;
      } else if (current_alpha_ > 0.001f) {
        current_alpha_ *= std::exp(-speed * dt_sec);
      } else {
        current_alpha_ = 0.0f;
      }
      keep_rendering = current_alpha_ > 0.0f;
    } else {
      // Smooth lerp toward target_alpha_
      const float t = 1.0f - std::exp(-speed * dt_sec);
      current_alpha_ += (target_alpha_ - current_alpha_) * t;
      if (std::abs(target_alpha_ - current_alpha_) < 0.001f) {
        current_alpha_ = target_alpha_;
      }
      keep_rendering = std::abs(target_alpha_ - current_alpha_) > 0.0f;
    }

    r = current_r_;
    g = current_g_;
    b = current_b_;
    alpha = current_alpha_;
  }

  applyColorAndAlpha(r, g, b, alpha);

  if (keep_rendering) {
    queueRender();
  }
}

}  // namespace rviz_vignette_plugin

PLUGINLIB_EXPORT_CLASS(rviz_vignette_plugin::ScreenVignetteDisplay, rviz_common::Display)
