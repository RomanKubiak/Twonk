#include "Transport.hpp"

/// @file Transport.cpp
/// @brief Play, pause and stop.

void Transport::play()
{
    if (currentState == State::paused)
        clock.resume();
    else if (currentState == State::stopped)
        clock.start(startTick);
    currentState = State::playing;
    publish();
}

void Transport::pause()
{
    if (currentState != State::playing)
        return;
    clock.pause();
    currentState = State::paused;
    publish();
}

void Transport::togglePlay()
{
    if (currentState == State::playing)
        pause();
    else
        play();
}

void Transport::stop()
{
    clock.stop();
    currentState = State::stopped;
    publish();
}

void Transport::update()
{
    clock.update();
    publish();
}

void Transport::publish()
{
    if (line && clock.version() != published) {
        line->publish(clock.line());
        published = clock.version();
    }
}
