#pragma once

class ISaveableSettingHost;
class MenuItem;

void setup_menu_session();
MenuItem* make_session_target_learn_control(ISaveableSettingHost* host);