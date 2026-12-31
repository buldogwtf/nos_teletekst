#include "nos_teletekst.h"
#include <cctype>
#include <string>
#include <vector>

namespace esphome::nos_teletekst {

using tessera::Font;
namespace ui = tessera::ui;

struct Row {
  std::string title, page;
};

static bool is_page(const std::string &w) {
  return w.size() == 3 && w[0] >= '1' && w[0] <= '8' && isdigit((unsigned char) w[1]) && isdigit((unsigned char) w[2]);
}

// The app sends page 101 as running text: "headline.. 121 headline 126 ...". A page number ends a headline
// when what follows starts a new one, so "3000 kilo" or "150 doden" stay part of their sentence.
static std::vector<Row> parse(const std::string &text) {
  std::vector<std::string> words;
  std::string word;
  for (size_t i = 0; i <= text.size();) {
    const unsigned char c = i < text.size() ? text[i] : ' ';
    const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (c == ' ') {
      if (!word.empty()) words.push_back(word);
      word.clear();
    } else if (c != 0xEE && c != 0xEF) {  // leave out teletext block graphics
      word += text.substr(i, n);
    }
    i += n;
  }
  std::vector<Row> rows;
  std::string title;
  for (size_t i = 0; i < words.size(); ++i) {
    std::string w = words[i];
    if (w == "nieuwsoverzicht") break;
    const std::string next = i + 1 < words.size() ? words[i + 1] : "";
    const bool ends = next.empty() || next == "nieuwsoverzicht" || !islower((unsigned char) next[0]);
    if (is_page(w) && ends) {
      if (title == "NOS Teletekst" || title.empty()) {
        title.clear();
        continue;
      }
      rows.push_back({title, w});
      title.clear();
      continue;
    }
    while (!w.empty() && w.back() == '.') w.pop_back();
    if (w.size() < 2 && title.empty()) continue;  // the spaced-out J O U R N A A L banner
    if (w.empty()) continue;
    if (!title.empty()) title += ' ';
    title += w;
  }
  return rows;
}

// A news page as running text: without the header, the spaced-out banner and the links at its foot.
static std::string article(const std::string &raw) {
  std::vector<std::string> words;
  std::string word;
  for (size_t i = 0; i <= raw.size();) {
    const unsigned char c = i < raw.size() ? raw[i] : ' ';
    const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (c == ' ') {
      if (word == "Teletekst" || word == "NOS" || is_page(word.substr(0, 3))) {
        if (words.empty()) word.clear();
      }
      if (!word.empty() && !(words.empty() && word.size() == 1)) words.push_back(word);
      word.clear();
    } else if (c != 0xEE && c != 0xEF) {
      word += raw.substr(i, n);
    }
    i += n;
  }
  static const char *const FOOT[] = {"binnenland", "buitenland", "sport", "verkeer", "weer", "nieuws", "voetbal", "volgende", "economie"};
  for (bool more = true; more && !words.empty();) {
    more = false;
    for (const char *f : FOOT)
      if (words.back() == f) more = true;
    if (more) words.pop_back();
  }
  std::string out;
  for (const auto &w : words) out += (out.empty() ? "" : " ") + w;
  return out;
}

static constexpr int MOST = 10;

class PageTile : public tessera::Tile {
 public:
  explicit PageTile(NosTeletekst *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    ui::set_card_color(tessera::CardColor::INSTRUMENT);
    head_ = ui::label(c.parent, Font::BODY, theme::INSTRUMENT_INK);
    ui::set_color(head_, tessera::Hue::YELLOW);
    for (int i = 0; i < MOST; ++i) {
      title_[i] = ui::label(c.parent, Font::BODY, theme::INSTRUMENT_INK);
      page_[i] = ui::label(c.parent, Font::BODY, theme::INSTRUMENT_INK);
      ui::set_color(page_[i], tessera::Hue::TEAL);
      ui::show(title_[i], false);
      ui::show(page_[i], false);
    }
    body_ = ui::label(c.parent, Font::BODY, theme::INSTRUMENT_INK);
    ui::show(body_, false);
    ui::set_text(head_, plugin_->text("name"));
    ui::put(head_, 0, 0, width_);
    message(plugin_->text("wait"));
  }

  void on_tick(uint32_t epoch) override {
    plugin_->refresh(epoch);
    if (seen_ == plugin_->version()) return;
    seen_ = plugin_->version();
    const bool front = plugin_->current() == "101";
    ui::set_text(head_, "NOS Teletekst " + plugin_->current());
    count_ = 0;
    const std::vector<Row> rows = front ? parse(plugin_->page_text()) : std::vector<Row>();
    const std::string text = front ? "" : article(plugin_->page_text());
    const bool waiting = !plugin_->loaded();
    ui::show(body_, !waiting && !text.empty());
    if (rows.empty()) {
      for (int i = 0; i < MOST; ++i) ui::show(title_[i], false), ui::show(page_[i], false);
      if (waiting) {
        message(plugin_->text("wait"));
      } else if (text.empty()) {
        message(plugin_->text("failed"));
      } else {
        const int y = ui::line_height(Font::BODY) + ui::mm(1);
        lv_label_set_long_mode(body_, LV_LABEL_LONG_WRAP);
        lv_obj_set_size(body_, width_, height_ - y);
        lv_obj_set_pos(body_, 0, y);
        ui::set_text(body_, text);
      }
      return;
    }
    const int top = ui::line_height(Font::BODY) + ui::mm(1);
    const int line = ui::line_height(Font::BODY);
    const int fits = std::max(1, (height_ - top) / line);
    const int count = std::min({int(rows.size()), fits, MOST});
    const int step = std::min((height_ - top) / count, line * 2);
    const int number = ui::text_width("888", Font::BODY);
    count_ = count, top_ = top, step_ = step;
    for (int i = 0; i < MOST; ++i) {
      const bool on = i < count;
      ui::show(title_[i], on);
      ui::show(page_[i], on);
      if (!on) continue;
      const int y = top + i * step;
      const int room = width_ - number - ui::mm(2);
      lv_obj_set_width(title_[i], room);
      lv_obj_set_height(title_[i], line);
      ui::marquee(title_[i]);  // only a headline too long for its line rolls
      ui::set_text(title_[i], rows[i].title);
      lv_obj_set_pos(title_[i], 0, y);
      ui::set_text(page_[i], rows[i].page);
      number_[i] = rows[i].page;
      lv_obj_set_pos(page_[i], width_ - number, y);
    }
  }

  // On page 101 a tap opens the headline under the finger. On a page it goes to the next subpage, after the last back.
  void on_tap() override {
    if (plugin_->current() != "101") {
      plugin_->go(plugin_->next_sub().empty() ? "101" : plugin_->next_sub());
    } else if (count_) {
      const int row = (tessera::tap_point().y - top_) / step_;
      plugin_->go(number_[std::max(0, std::min(row, count_ - 1))]);
    } else {
      return;
    }
    on_tick(0);
  }

 private:
  void message(const std::string &text) {
    ui::show(title_[0], true);
    lv_obj_set_width(title_[0], width_);
    ui::set_text(title_[0], text);
    lv_obj_set_pos(title_[0], 0, ui::line_height(Font::BODY) + ui::mm(1));
  }

  NosTeletekst *plugin_;
  int width_ = 0, height_ = 0;
  bool filled_ = false;
  uint32_t seen_ = 0;
  int count_ = 0, top_ = 0, step_ = 1;
  std::string number_[MOST];
  lv_obj_t *body_{};
  lv_obj_t *head_{}, *title_[MOST]{}, *page_[MOST]{};
};

// A long text is only given to a fetch the screen asks for, so the plugin asks, every two minutes.
void NosTeletekst::refresh(uint32_t epoch) {
  if (!epoch || (next_ && epoch < next_)) return;
  JsonDocument request;
  request["ask"] = "fetch:page";
  request["data"]["page"] = current_;
  request["data"]["part"] = 0;
  asked_ = tessera::send(this, request.as<JsonObjectConst>());
  next_ = epoch + (asked_ ? 120 : 15);
}

void NosTeletekst::on_message(JsonObjectConst message) {
  if (!asked_ || message["re"].as<uint32_t>() != asked_) return;
  std::string text;
  for (JsonVariantConst part : message["result"]["body"]["text"].as<JsonArrayConst>()) {
    text += part | "";
    text += ' ';
  }
  // Keep the last page when an update fails.
  if (!text.empty()) {
    text_ = text;
    sub_ = message["result"]["sub"] | "";
  }
  loaded_ = true;
  ++version_;
}

void NosTeletekst::setup() {
  add_tile("page101", [this]() { return new PageTile(this); });
}

}  // namespace esphome::nos_teletekst
