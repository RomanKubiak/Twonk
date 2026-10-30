#include "Transport.hpp"

void Transport::play()
{
    if (currentState == State::paused)
        clock.resume();
    else if (currentState == State::stopped)
        clock.start();
    currentState = State::playing;
}

void Transport::pause()
{
    if (currentState != State::playing)
        return;
    clock.pause();
    currentState = State::paused;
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
}
