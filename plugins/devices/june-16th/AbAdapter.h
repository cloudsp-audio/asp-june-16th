#pragma once

#include "abcompare/AbCompare.h"
#include "ui/topbar/AbSwitch.h"

// Lets the shared top bar drive this processor's A/B backend.
class June16thAbAdapter : public analog::topbar::AbSwitch {
  public:
    explicit June16thAbAdapter(analog::abcompare::AbCompare &backend) : backend_(backend) {}

    int activeSlot() const override { return backend_.activeSlot(); }
    void select(int slot) override { backend_.select(slot); }
    void copyAToB() override { backend_.copyAToB(); }
    void addListener(juce::ChangeListener *listener) override {
        backend_.addChangeListener(listener);
    }
    void removeListener(juce::ChangeListener *listener) override {
        backend_.removeChangeListener(listener);
    }

  private:
    analog::abcompare::AbCompare &backend_;
};
