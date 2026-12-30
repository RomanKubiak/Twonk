#pragma once

/// @file Faust.hpp
/// @brief The little of Faust's own headers that the class made of pultec.dsp asks for: a place for its values.

#include <cstring>


struct Meta {
    void declare(const char*, const char*) {}
};
/// @brief Finds the places of the values by their names.
struct UI {
    static constexpr int most = 16;
    const char* names[most]{};
    float* places[most]{};
    int count = 0;
    void openVerticalBox(const char*) {}
    void openHorizontalBox(const char*) {}
    void closeBox() {}
    void declare(float*, const char*, const char*) {}
    void addHorizontalSlider(const char* name, float* place, float, float, float, float)
    {
        if (count < most) names[count] = name, places[count++] = place;
    }
    float* of(const char* name) const
    {
        for (int i = 0; i < count; ++i)
            if (std::strcmp(names[i], name) == 0) return places[i];
        return nullptr;
    }
};
