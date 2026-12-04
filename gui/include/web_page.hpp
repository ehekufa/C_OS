#ifndef COS_WEB_PAGE_HPP
#define COS_WEB_PAGE_HPP

#include "cos_lvgl.hpp"
#include "http_client.h"

namespace cos_web {

void begin(const char* url);
void on_http_result(uint32_t generation, http_client_state_t state,
                    const char* final_url, const char* content_type,
                    const char* body, size_t body_length, bool truncated);
void set_http_generation(uint32_t generation);
bool next_resource_url(char* out, size_t out_size);
bool has_document();
bool is_loading();
const char* title();
const char* base_url();
const char* console_text();
const char* status_text();
void render(lv_obj_t* parent, bool dark, const cos_lvgl::Fonts& fonts,
            lv_event_cb_t link_callback);

} // namespace cos_web

#endif /* COS_WEB_PAGE_HPP */
