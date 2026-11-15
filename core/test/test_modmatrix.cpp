// The MOD routes: [source] [amount] [destination], parameter or control at either end.

#include "AdcCalibration.hpp"
#include "ModMatrix.hpp"
#include "Parameters.hpp"
#include "Prefs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main()
{
    Parameters params;
    Parameter& cutoff = params.add("track.0.cutoff", "Cutoff", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
    Parameter& decay = params.add("track.0.decay", "Decay", ParamKind::real, 0, 1, 0.01f, 0.2f, ParamRole::none, 0);
    Parameter& level = params.add("track.1.level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::none, 1);
    // effects' parameters: destinations only
    params.add("track.0.fx1.p2", "P2", ParamKind::real, 0, 1, 0.02f, 0, ParamRole::none, 0);
    params.add("bus.a.level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::none, 0);
    params.add("master.eq.p1", "Low", ParamKind::real, 0, 1, 0.02f, 0.5f, ParamRole::none, 0);
    params.add("input.comp.on", "Comp", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0);
    params.add("input.level", "Level", ParamKind::real, -60, 6, 0.5f, -60, ParamRole::none, 0);

    // --- parameter to parameter -----------------------------------------------------
    {
        ModMatrix m;
        m.add();
        m.routes()[0] = {"param:track.0.cutoff", 1.0f, "param:track.0.decay"};
        ModMatrix::ControlInputs in;
        ModMatrix::ControlOutputs out;
        cutoff.setNormalized(0.8f);
        m.evaluate(params, in, out);
        ck("a parameter drives another", near(decay.normalized(), 0.8f));

        m.routes()[0].amount = 0.5f;
        m.routes()[0].lastSource = -1.0f;
        m.evaluate(params, in, out);
        ck("scaled by the amount", near(decay.normalized(), 0.4f));

        m.routes()[0].amount = -1.0f;
        m.routes()[0].lastSource = -1.0f;
        m.evaluate(params, in, out);
        ck("a negative amount turns it upside down", near(decay.normalized(), 0.2f));

        // the screen moves the destination while the source rests: it must stay moved
        decay.setNormalized(0.9f);
        m.evaluate(params, in, out);
        ck("a source at rest leaves the destination to the screen", near(decay.normalized(), 0.9f));
        cutoff.setNormalized(0.3f);
        m.evaluate(params, in, out);
        ck("and takes it back when it moves", near(decay.normalized(), 0.7f));
    }

    // --- control to parameter, parameter to control -----------------------------------
    {
        ModMatrix m;
        m.add();
        m.add();
        m.add();
        m.routes()[0] = {"ctl:joy.a2", 1.0f, "param:track.1.level"};
        m.routes()[1] = {"param:track.0.cutoff", 1.0f, "ctl:neo.led.g"};
        m.routes()[2] = {"ctl:neoslider", 1.0f, "ctl:dac.b"};
        ck("routes on controls need the probe", m.usesControls());

        ModMatrix::ControlInputs in;
        in.joystick = true;
        in.ads = {0.0f, 0.1f, 0.25f, 0.0f};
        in.neoSlider = true;
        in.neo = 0.6f;
        ModMatrix::ControlOutputs out;
        cutoff.setNormalized(1.0f);
        m.evaluate(params, in, out);
        ck("the joystick drives a parameter", near(level.normalized(), 0.25f));
        ck("a parameter lights an LED", out.ledSet[1] && near(out.led[1], 1.0f) && !out.ledSet[0]);
        ck("the slider drives the DAC", out.dacSet[1] && near(out.dac[1], 0.6f) && !out.dacSet[0]);

        // a control that is not there does nothing
        ModMatrix::ControlInputs none;
        level.setNormalized(0.9f);
        ModMatrix::ControlOutputs out2;
        m.evaluate(params, none, out2);
        ck("an absent control leaves its destination alone", near(level.normalized(), 0.9f) && !out2.dacSet[1]);
    }

    // --- sessions ------------------------------------------------------------------------
    {
        ModMatrix m;
        m.add();
        m.add();
        m.routes()[0] = {"ctl:hat.ad3", -0.25f, "param:track.0.cutoff"};
        m.routes()[1] = {"", 1.0f, ""};
        const std::string text = m.capture();
        ModMatrix back;
        std::string line;
        std::size_t start = 0;
        while (start < text.size()) {
            const std::size_t end = text.find('\n', start);
            line = text.substr(start, end - start);
            if (line.rfind("mod ", 0) == 0) back.applyRecord(line.substr(4));
            start = end + 1;
        }
        ck("routes come back from a session", back.routes().size() == 2 &&
           back.routes()[0].source == "ctl:hat.ad3" && near(back.routes()[0].amount, -0.25f) &&
           back.routes()[0].destination == "param:track.0.cutoff");
        ck("and an empty one stays empty", back.routes()[1].source.empty() && back.routes()[1].destination.empty());
    }
    {
        ModMatrix m;
        int added = 0;
        while (m.add()) ++added;
        ck("the list holds as many routes as it says", added == ModMatrix::maxRoutes);
        const std::vector<ModMatrix::Endpoint> src = ModMatrix::sources(params);
        const auto has = [](const std::vector<ModMatrix::Endpoint>& list, const char* key) {
            return std::any_of(list.begin(), list.end(), [key](const ModMatrix::Endpoint& e) { return e.key == key; });
        };
        ck("the source list starts with OFF and the controls", src.size() == 1 + 13 + 4 && src[1].key == "ctl:neoslider");
        ck("effect parameters are not offered as sources",
           !has(src, "param:track.0.fx1.p2") && !has(src, "param:bus.a.level") &&
           !has(src, "param:master.eq.p1") && !has(src, "param:input.comp.on"));
        ck("but the input's own level is", has(src, "param:input.level"));
        const std::vector<ModMatrix::Endpoint> dst = ModMatrix::destinations(params);
        ck("as destinations the effects stay", dst.size() == 1 + 5 + 8 && has(dst, "param:track.0.fx1.p2") &&
           has(dst, "param:bus.a.level"));
    }

    // --- usable ranges of the analogue inputs -------------------------------------------
    {
        const char* file = "/tmp/groovecan-test-prefs.conf";
        std::remove(file);
        Prefs prefs;
        prefs.load(file);
        AdcCalibration cal;
        cal.load(prefs);
        ck("an input never set spans the converter", near(cal.normalize("ads.a1", 1.024, 2.048), 0.5f));
        // the joystick as it was: about 1.0 V at one end, the 2.048 V top at the other
        cal.setMin("ads.a1", 1.02, 2.048);
        cal.setMax("ads.a1", 2.048, 2.048);
        ck("MIN and MAX make its travel the whole 0..1", near(cal.normalize("ads.a1", 1.02, 2.048), 0.0f) &&
           near(cal.normalize("ads.a1", 2.048, 2.048), 1.0f));
        ck("and its centre lands near the middle", std::fabs(cal.normalize("ads.a1", 1.55, 2.048) - 0.5f) < 0.03f);
        ck("past the ends it clamps", near(cal.normalize("ads.a1", 0.5, 2.048), 0.0f));
        ck("other inputs are untouched", near(cal.normalize("ads.a2", 1.024, 2.048), 0.5f));
        AdcCalibration again;
        Prefs reread;
        reread.load(file);
        again.load(reread);
        ck("the range survives a restart", again.isSet("ads.a1") && near(again.normalize("ads.a1", 2.048, 2.048), 1.0f));
        cal.reset("ads.a1");
        ck("R puts it back to the whole span", !cal.isSet("ads.a1") && near(cal.normalize("ads.a1", 1.024, 2.048), 0.5f));
        std::remove(file);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
