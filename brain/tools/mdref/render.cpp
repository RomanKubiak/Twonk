// Our drums at the knobs of mdref's job lines, for compare.py. usage: render outdir < jobs; writes <name>.f32 (mono).
#include "Machina.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

int main(int count, char **arg) {
    if (count < 2)
        return 1;
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream words(line);
        std::string name, word;
        int machine = 0, index, value;
        float seconds = 0, knob[8] = {};
        words >> name >> machine >> seconds;
        while (words >> word)
            if (std::sscanf(word.c_str(), "p%d=%d", &index, &value) == 2 && index < 8)
                knob[index] = float(value);
        const auto drum = machina::makeDrum(machine);
        if (!drum) {
            std::cerr << name << ": no model of machine " << machine << " yet\n";
            continue;
        }
        machina::OutPath path;
        drum->hit(knob);
        std::vector<float> out(size_t(seconds * machina::kRate));
        for (float &x : out)
            x = path(drum->next());
        std::ofstream(std::string(arg[1]) + "/" + name + ".f32", std::ios::binary)
            .write(reinterpret_cast<const char *>(out.data()), std::streamsize(out.size() * sizeof(float)));
    }
}
