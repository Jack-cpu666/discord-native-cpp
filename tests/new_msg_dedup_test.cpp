#include "../src/discord_app/models.hpp"
#include <cassert>
#include <iostream>

int main() {
    discord::AppState st;
    st.PopulateDefaultWorkspace();

    // 1. Same-ID reuse via production CreateOrOpenNewMessage() preserves messages & draft
    st.SwitchActiveChannel("dm_2");
    st.composer_text = "Draft Alpha";
    st.SwitchActiveChannel("dm_3");
    assert(st.composer_text.empty());

    size_t count_before = st.dm_channels.size();
    st.new_msg_selected_ids = {"u_2"};
    st.CreateOrOpenNewMessage();
    assert(st.dm_channels.size() == count_before);
    assert(st.active_channel_id == "dm_2");
    assert(st.composer_text == "Draft Alpha");

    // 2. Two distinct IDs sharing display_name "Alex Chen" do NOT merge
    discord::User other_alex = st.friends[0];
    other_alex.id = "u_999";
    other_alex.username = "alex_other";
    st.friends.push_back(other_alex);

    st.new_msg_selected_ids = {"u_999"};
    st.CreateOrOpenNewMessage();
    assert(st.dm_channels.size() == count_before + 1);
    assert(st.active_channel_id != "dm_2");
    assert(st.composer_text.empty());

    std::cout << "PASS: new_msg_dedup_test (production CreateOrOpenNewMessage)\n";
    return 0;
}
