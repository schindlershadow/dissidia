// games/dissidia/runtime/nt_form.h - a second form for added fighters (nt_form.cpp), called by roster.cpp
#pragma once
#include <cstdint>
#include <string>
bool dissidia_nt_form_token(int charId, const std::string& key, const std::string& value);   // true: the token is one of form=, formdrain=, formparts=, formfeathers=
void dissidia_nt_form_sets(uint8_t* rdram, uint8_t* record, int charId);                      // his save record: no form without attacks
void dissidia_nt_form_install();
