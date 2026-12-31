#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"
#include <string>

namespace esphome::nos_teletekst {

class NosTeletekst : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  // Tessera gives an answer to the plugin, not to a tile: it is kept here for every tile to draw.
  void refresh(uint32_t epoch);
  void on_message(JsonObjectConst message) override;
  const std::string &page_text() const { return text_; }
  uint32_t version() const { return version_; }
  const std::string &current() const { return current_; }
  const std::string &next_sub() const { return sub_; }
  bool loaded() const { return loaded_; }
  // Another page: asked at the next tick.
  void go(const std::string &page) { current_ = page, sub_.clear(), text_.clear(), loaded_ = false, next_ = 0, asked_ = 0, ++version_; }

 private:
  std::string text_, sub_, current_ = "101";
  bool loaded_ = false;
  uint32_t asked_ = 0, next_ = 0, version_ = 0;
};

}  // namespace esphome::nos_teletekst
