//
//  ConvertTool.cpp
//  OpenKey
//
//  Created by Tuyen on 9/4/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//
#include <locale>
#include <codecvt>
#include "ConvertTool.h"
#include "Engine.h"
#include <iostream>
#include <memory.h>

//option
bool convertToolDontAlertWhenCompleted = false;
bool convertToolToAllCaps = false;
bool convertToolToAllNonCaps = false;
bool convertToolToCapsFirstLetter = false;
bool convertToolToCapsEachWord = false;
bool convertToolRemoveMark = false;
Uint8 convertToolFromCode = 0;
Uint8 convertToolToCode = 0;
int convertToolHotKey = 0;

static vector<Uint8> _breakCode = {'.', '?', '!'};

static bool findKeyCode(const Uint32& charCode, const Uint8& code, int& j, int& k) {
    //find character which has tone/mark
    for (map<Uint32, vector<Uint16>>::iterator it = _codeTable[code].begin(); it != _codeTable[code].end(); ++it) {
        for (int z = 0; z < it->second.size(); z++) {
            if (charCode == it->second[z]) {
                j = it->first;
                k = z;
                return true;
            }//end if
        }
    }
    return false;
}

static Uint16 getUnicodeCompoundMarkIndex(const Uint16& mark) {
    for (int i = 0; i < 5; i++) {
        if (mark == _unicodeCompoundMark[i]) {
            return ((i + 1) << 13);
        }
    }
    return 0;
}

//The tables pack two characters into one value, so only units that the source encoding
//can produce may be looked up: otherwise unrelated characters match.
static bool isSingleUnit(const Uint16& unit) {
    switch (convertToolFromCode) {
        case 2: //VNI
        case 4: //1258
            return unit <= 0xFF;
        case 3: //Unicode Compound
            return unit < 0x2000;
        default:
            return true;
    }
}

static bool findPair(const wchar_t& first, const wchar_t& second, int& j, int& k) {
    Uint16 pair = 0;
    if (convertToolFromCode == 2 || convertToolFromCode == 4) {
        if (first <= 0xFF && second <= 0xFF)
            pair = (Uint16)(first | (second << 8));
    } else if (convertToolFromCode == 3) {
        Uint16 mark = getUnicodeCompoundMarkIndex(second);
        if (mark > 0 && first < 0x2000)
            pair = (Uint16)first | mark;
    }
    return pair != 0 && findKeyCode(pair, convertToolFromCode, j, k);
}

string convertUtil(const string& sourceString) {
    wstring data = utf8ToWideString(sourceString);
    Uint16 t = 0, target;
    int j = 0, k = 0;
    vector<wchar_t> _temp;
    bool hasBreak = false;
    bool shouldUpperCase = false;
    if (convertToolToCapsFirstLetter || convertToolToCapsEachWord)
        shouldUpperCase = true;
    if (convertToolToAllNonCaps)
        shouldUpperCase = false;
    
    for (int i = 0; i < data.size(); i++) {
        //find char with tone/mark: two units first, then one
        bool found = false;
        if (i < data.size() - 1 && findPair(data[i], data[i+1], j, k)) {
            found = true;
            i++;
        } else {
            t = (Uint16)data[i];
            found = isSingleUnit(t) && findKeyCode(t, convertToolFromCode, j, k);
        }
        
        if (found) {
            if (convertToolToAllCaps || shouldUpperCase)
                k &= ~1; //capital form
            else
                k |= 1;
            target = _codeTable[convertToolToCode][j][k];
            
            //remove mark/tone
            if (convertToolRemoveMark) {
                target = keyCodeToCharacter((Uint8)j);
                if (convertToolToAllCaps) {
                    target = towupper(target);
                } else if (convertToolToAllNonCaps) {
                    target = towlower(target);
                }
            }
            
            if (convertToolToCode == 0 || convertToolToCode == 1) { //Unicode
                _temp.push_back(target);
            } else if (convertToolToCode == 2 || convertToolToCode == 4) { //VNI, VN Locale 1258
                if (HIBYTE(target) > 32) {
                    _temp.push_back((Uint8)target);
                    _temp.push_back(target>>8);
                } else {
                    _temp.push_back((Uint8)target);
                }
            } else if (convertToolToCode == 3) { //Unicode Compound
                if ((target >> 13) > 0) {
                    _temp.push_back(target & 0x1FFF);
                    _temp.push_back(_unicodeCompoundMark[(target>>13) - 1]);
                } else {
                    _temp.push_back(target);
                }
            }
            shouldUpperCase = false;
            hasBreak = false;
            continue;
        }
        
        //if dont find => normal char
        if (convertToolToAllCaps || shouldUpperCase)
            _temp.push_back(towupper(data[i]));
        else if (convertToolToAllNonCaps || !shouldUpperCase)
            _temp.push_back(towlower(data[i]));
        else
            _temp.push_back(data[i]);
        
        if (t == '\n' || (hasBreak && t == ' ')) {
            if (convertToolToCapsFirstLetter || convertToolToCapsEachWord)
                shouldUpperCase = true;
        } else if (t == ' ' && convertToolToCapsEachWord) {
            shouldUpperCase = true;
        } else if (std::find(_breakCode.begin(), _breakCode.end(), t) != _breakCode.end()) {
            hasBreak = true;
        } else {
            shouldUpperCase = false;
            hasBreak = false;
        }
    }
    _temp.push_back(0);
    wstring str(_temp.begin(), _temp.end());
    return wideStringToUtf8(str);
}

