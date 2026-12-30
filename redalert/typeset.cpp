// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "typeset.h"

template <class F> void HouseTrackingClass::For_Each(F function)
{
    function(BScan.Bits);
    function(ActiveBScan.Bits);
    function(OldBScan.Bits);
    function(UScan.Bits);
    function(ActiveUScan.Bits);
    function(OldUScan.Bits);
    function(IScan.Bits);
    function(ActiveIScan.Bits);
    function(OldIScan.Bits);
    function(AScan.Bits);
    function(ActiveAScan.Bits);
    function(OldAScan.Bits);
    function(VScan.Bits);
    function(ActiveVScan.Bits);
    function(OldVScan.Bits);
    function(BQuantity.Counts);
    function(UQuantity.Counts);
    function(IQuantity.Counts);
    function(AQuantity.Counts);
    function(VQuantity.Counts);
}

void HouseTrackingClass::Clear(void)
{
    For_Each([](auto& items) { items.clear(); });
}

void HouseTrackingClass::Save(Pipe& pipe) const
{
    const_cast<HouseTrackingClass*>(this)->For_Each([&](auto& items) {
        int count = (int)items.size();
        pipe.Put(&count, sizeof(count));
        if (count > 0) {
            pipe.Put(items.data(), count * (int)sizeof(items[0]));
        }
    });
}

bool HouseTrackingClass::Load(Straw& straw)
{
    bool is_loaded = true;
    For_Each([&](auto& items) {
        items.clear();
        int count = 0;
        if (!is_loaded || straw.Get(&count, sizeof(count)) != sizeof(count) || count < 0 || count > MAX_TYPES) {
            is_loaded = false;
            return;
        }
        items.resize(count);
        int size = count * (int)sizeof(items[0]);
        if (size > 0 && straw.Get(items.data(), size) != size) {
            is_loaded = false;
        }
    });
    return (is_loaded);
}
