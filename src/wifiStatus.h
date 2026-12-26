#ifndef WIFI_STATUS_H
#define WIFI_STATUS_H

// Records why the station got disconnected and logs it.
void initWifiStatus();

// The setup screen only shows the reason while the config portal is open.
void setPortalOpen(bool open);

// Draws the last failure over the setup screen, once per change.
void showWifiErrorInPortal();

#endif // WIFI_STATUS_H
