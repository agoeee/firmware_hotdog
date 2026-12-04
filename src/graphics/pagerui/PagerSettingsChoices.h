// Generated from the firmware protobuf headers by gen/choices.py. Option lists for the settings screens.
#pragma once
#include "PagerSettings.h"

namespace pagerui
{

constexpr Choice C_ROLE[] = {{0, "Client"},        {1, "Client mute"},    {2, "Router"},       {3, "Router client"},
                             {4, "Repeater"},      {5, "Tracker"},        {6, "Sensor"},       {7, "TAK"},
                             {8, "Client hidden"}, {9, "Lost and found"}, {10, "TAK tracker"}, {11, "Router late"},
                             {12, "Client base"}};
constexpr Choice C_REBROADCAST[] = {{0, "All"},  {1, "All skip decoding"}, {2, "Local only"}, {3, "Known only"},
                                    {4, "None"}, {5, "Core portnums only"}};
constexpr Choice C_BUZZER[] = {
    {0, "All enabled"}, {1, "Disabled"}, {2, "Notifications only"}, {3, "System only"}, {4, "Direct msg only"}};
constexpr Choice C_GPS_MODE[] = {{0, "Disabled"}, {1, "Enabled"}, {2, "Not present"}};
constexpr Choice C_ADDRESS_MODE[] = {{0, "DHCP"}, {1, "STATIC"}};
constexpr Choice C_UNITS[] = {{0, "Metric"}, {1, "Imperial"}};
constexpr Choice C_OLED[] = {{0, "Auto"},   {1, "SSD1306"},        {2, "SH1106"},
                             {3, "SH1107"}, {4, "SH1107 128 128"}, {5, "SH1107 rotated"}};
constexpr Choice C_DISPLAY_MODE[] = {{0, "Default"}, {1, "Twocolor"}, {2, "Inverted"}, {3, "Color"}};
constexpr Choice C_COMPASS[] = {
    {0, "Degrees 0"},          {1, "Degrees 90"},          {2, "Degrees 180"},          {3, "Degrees 270"},
    {4, "Degrees 0 inverted"}, {5, "Degrees 90 inverted"}, {6, "Degrees 180 inverted"}, {7, "Degrees 270 inverted"}};
constexpr Choice C_REGION[] = {
    {0, "UNSET"},      {1, "US"},         {2, "EU_433"},     {3, "EU_868"},  {4, "CN"},        {5, "JP"},       {6, "ANZ"},
    {7, "KR"},         {8, "TW"},         {9, "RU"},         {10, "IN"},     {11, "NZ_865"},   {12, "TH"},      {13, "LORA_24"},
    {14, "UA_433"},    {15, "UA_868"},    {16, "MY_433"},    {17, "MY_919"}, {18, "SG_923"},   {19, "PH_433"},  {20, "PH_868"},
    {21, "PH_915"},    {22, "ANZ_433"},   {23, "KZ_433"},    {24, "KZ_863"}, {25, "NP_865"},   {26, "BR_902"},  {27, "ITU1_2M"},
    {28, "ITU2_2M"},   {29, "EU_866"},    {30, "EU_874"},    {31, "EU_917"}, {32, "EU_N_868"}, {33, "ITU3_2M"}, {34, "ITU1_70CM"},
    {35, "ITU2_70CM"}, {36, "ITU3_70CM"}, {37, "ITU2_125CM"}};
constexpr Choice C_PRESET[] = {
    {0, "Long fast"},    {1, "Long slow"},     {2, "Very long slow"}, {3, "Medium slow"}, {4, "Medium fast"},  {5, "Short slow"},
    {6, "Short fast"},   {7, "Long moderate"}, {8, "Short turbo"},    {9, "Long turbo"},  {10, "Lite fast"},   {11, "Lite slow"},
    {12, "Narrow fast"}, {13, "Narrow slow"},  {14, "Tiny fast"},     {15, "Tiny slow"},  {16, "Medium turbo"}};
constexpr Choice C_PAIRING[] = {{0, "Random pin"}, {1, "Fixed pin"}, {2, "No pin"}};
constexpr Choice C_SIGNATURE[] = {{0, "Compatible"}, {1, "Balanced"}, {2, "Strict"}};
constexpr Choice C_SERIAL_BAUD[] = {{0, "Default"}, {1, "110"},     {2, "300"},     {3, "600"},    {4, "1200"},   {5, "2400"},
                                    {6, "4800"},    {7, "9600"},    {8, "19200"},   {9, "38400"},  {10, "57600"}, {11, "115200"},
                                    {12, "230400"}, {13, "460800"}, {14, "576000"}, {15, "921600"}};
constexpr Choice C_SERIAL_MODE[] = {{0, "Default"},   {1, "Simple"},  {2, "Proto"},     {3, "Text msg"},
                                    {4, "NMEA"},      {5, "CalTopo"}, {6, "WS85"},      {7, "Ve direct"},
                                    {8, "Ms config"}, {9, "Log"},     {10, "Log text"}, {11, "Modbus"}};
constexpr Choice C_AUDIO_BAUD[] = {{0, "Default"}, {1, "3200"}, {2, "2400"}, {3, "1600"}, {4, "1400"}, {5, "1300"},
                                   {6, "1200"},    {7, "700"},  {8, "700b"}, {9, "700c"}, {10, "450"}};
constexpr Choice C_TRIGGER[] = {{0, "Logic low"},
                                {1, "Logic high"},
                                {2, "Falling edge"},
                                {3, "Rising edge"},
                                {4, "Either edge active low"},
                                {5, "Either edge active high"}};
constexpr Choice C_TEAM[] = {{0, "Unspecifed color"}, {1, "White"},       {2, "Yellow"}, {3, "Orange"},
                             {4, "Magenta"},          {5, "Red"},         {6, "Maroon"}, {7, "Purple"},
                             {8, "Dark blue"},        {9, "Blue"},        {10, "Cyan"},  {11, "Teal"},
                             {12, "Green"},           {13, "Dark green"}, {14, "Brown"}};
constexpr Choice C_TAK_ROLE[] = {{0, "Unspecifed"}, {1, "Teammember"},      {2, "Teamlead"}, {3, "Hq"}, {4, "Sniper"},
                                 {5, "Medic"},      {6, "Forwardobserver"}, {7, "RTO"},      {8, "K9"}};
constexpr Choice C_CHANNEL_ROLE[] = {{0, "Disabled"}, {1, "Primary"}, {2, "Secondary"}};
constexpr Choice C_POSITION_FLAGS[] = {{0, "Unset"},       {1, "Altitude"},  {2, "Altitude MSL"}, {4, "Geoidal separation"},
                                       {8, "DOP"},         {16, "HVDOP"},    {32, "Satinview"},   {64, "Seq no"},
                                       {128, "Timestamp"}, {256, "Heading"}, {512, "Speed"}};

} // namespace pagerui
