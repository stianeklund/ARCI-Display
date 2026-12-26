// The state of the antennas as the task of the connection keeps it. The screens may only see it in the subject, which
// gets its copies in the LVGL task.
#include "antenna_control.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "nvs.h"
#include "radio/radio_subject_updater.h"
#include "radio/radio_subjects.h"

namespace {
std::string s_flash;
std::vector<antenna_system_state_t> s_queue;  // Sent to the LVGL task, not there yet
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

const antenna_system_state_t &seen() {
    return *static_cast<const antenna_system_state_t *>(lv_subject_get_pointer(&radio_antenna_state_subject));
}
bool name_is(int antenna, const char *name) { return std::strcmp(seen().antennas[antenna - 1].name, name) == 0; }

void lvgl_task_runs() {
    for (const antenna_system_state_t &state : s_queue) {
        *static_cast<antenna_system_state_t *>(const_cast<void *>(lv_subject_get_pointer(&radio_antenna_state_subject))) = state;
    }
    s_queue.clear();
}

void test_the_names_of_the_last_connection() {
    s_flash.assign(MAX_ANTENNA_RELAYS * ANTENNA_NAME_MAX_LENGTH, '\0');
    s_flash.replace(ANTENNA_NAME_MAX_LENGTH, 4, "Yagi");
    antenna_control_init();
    lvgl_task_runs();
    check(name_is(2, "Yagi"), "the saved names are not shown before the server answers");
    check(!seen().reported, "the server has not told anything yet");
}

void test_new_names_come_together() {
    antenna_set_name(1, "Beam");
    antenna_set_name(2, "Loop");
    lvgl_task_runs();
    check(name_is(2, "Yagi"), "a name changes under the hands of the LVGL task");
    antenna_publish_names();
    check(name_is(2, "Yagi"), "a name changes before the LVGL task takes it");
    lvgl_task_runs();
    check(name_is(1, "Beam") && name_is(2, "Loop"), "the new names are not shown");
}

void test_the_names_stay_with_a_new_state() {
    const uint8_t available[] = {1, 2, 3};
    antenna_update_status_from_server(2, available, 3);
    lvgl_task_runs();
    check(seen().reported && seen().active_antenna == 2 && seen().antennas[2].available && !seen().antennas[3].available,
          "the state of the server is not shown");
    check(name_is(2, "Loop"), "a new state brings other names");
    antenna_update_status_from_server(2, available, 3);
    check(s_queue.empty(), "an equal state is sent again");
}
}  // namespace

bool radio_subject_set_pointer_async_wait(lv_subject_t *subject, const void *data, size_t size, uint32_t) {
    check(subject == &radio_antenna_state_subject && size == sizeof(antenna_system_state_t), "another subject is set");
    s_queue.push_back(*static_cast<const antenna_system_state_t *>(data));
    return true;
}

esp_err_t nvs_open(const char *, nvs_open_mode_t, nvs_handle_t *handle) {
    *handle = 1;
    return ESP_OK;
}
void nvs_close(nvs_handle_t) {}
esp_err_t nvs_get_blob(nvs_handle_t, const char *, void *value, size_t *length) {
    std::memcpy(value, s_flash.data(), *length);
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t, const char *, const void *value, size_t length) {
    s_flash.assign(static_cast<const char *>(value), length);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }

int main() {
    lv_init();
    radio_subjects_init();
    test_the_names_of_the_last_connection();
    test_new_names_come_together();
    test_the_names_stay_with_a_new_state();
    if (s_failures == 0) std::printf("all good\n");
    return s_failures == 0 ? 0 : 1;
}
