#pragma once
/*  The version and its build in one ("1.0.0 (Build 960)", decision 0234), where a
    copy of Kalibre has to be told from every other: crash reports and a song's
    activity log. Both numbers come from CMakeLists.txt; none is written here. */
#define KALIBRE_TEXT_OF_2(x) #x
#define KALIBRE_TEXT_OF(x) KALIBRE_TEXT_OF_2 (x)
#define KALIBRE_VERSION_AND_BUILD KALIBRE_VERSION " (Build " KALIBRE_TEXT_OF (KALIBRE_BUILD) ")"
