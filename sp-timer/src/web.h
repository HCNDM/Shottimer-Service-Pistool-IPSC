#pragma once

void webBegin();     // start HTTP server (called by the WiFi task once connected / hotspot up)
void webEnd();
void webHandle();    // call often from the WiFi task
