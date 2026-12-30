#!/bin/sh
# pultec.dsp to Pultec.hpp, after a change of it; needs Faust (2.88 made the one here).
cd "$(dirname "$0")" || exit 1
{
    echo '// Made by faust.sh from pultec.dsp: not by hand. GPL-3.0, as that is.'
    printf '#pragma once\n#include "Faust.hpp"\n#include <algorithm>\n#include <cmath>\n#include <cstdint>\n'
    faust -lang cpp -double -cn Pultec -nvi -scn '' pultec.dsp | sed -e '/^#include/d' -e 's/^ private:/ public:   \/\/ Engine.hpp reads its states for the curve/' -e 's/[ \t]*$//'
} > Pultec.hpp
