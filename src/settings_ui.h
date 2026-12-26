#pragma once
// Pages opened from the Settings screen: Wi-Fi list, keyboard, outage group.
bool openSettingsPage(int x, int y);   // tap on the Settings screen; false = not on a row
bool settingsPageOpen();
void settingsPageTap(int x, int y);
void updateSettingsPage();             // call often while a page is open
