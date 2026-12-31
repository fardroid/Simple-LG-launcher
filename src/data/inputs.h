// What is plugged into the TV's inputs: the names the devices announce over HDMI (HDMI-CEC). The TV's list of inputs has them
// (device_on); older webOS keeps them in a list of its own (device_names; Hearth's lib/inputs.ts, its pull request 16 by Obednal97).
#pragma once

#include <map>
#include <string>

/** The name of the device on an input, from its entry in getAllInputStatus (`input`, as JSON): the player's when it is behind a
 *  soundbar or receiver, else the first one's; empty when the TV names none. */
std::string device_on (const std::string &input);

/** The TV service's device list (com.webos.service.tv.externaldevice/getExternalInputStatusList), asked as root. */
extern const char *CEC_LIST_URI;
/** Port (1: HDMI 1) to the name of the first named device on it, from that call's reply; empty when the reply is not such a list.
 *  A device's port is its portId, or the first digit of its physical address (0x2000: HDMI 2). */
std::map<int, std::string> device_names (const std::string &reply);

/** What LG's own input list gives an HDMI app so that a soundbar or receiver on that input switches to the player behind it and
 *  wakes it. `reply`: getAllInputStatus; `app`: com.webos.app.hdmiN.
 *  The launch parameters as JSON, only when there is exactly one player behind the receiver; "" for anything else (a device
 *  plugged in directly, several of them, a reply that is not clear): the input is opened plainly then. */
std::string player_behind (const std::string &reply, const std::string &app);
/** 1-9 for com.webos.app.hdmi1-9, else 0. */
int hdmi_port (const std::string &app);
