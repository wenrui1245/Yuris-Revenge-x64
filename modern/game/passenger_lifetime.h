// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class AbstractClass;
class FootClass;
namespace ObjectLinks {
// Address lookup first. Fetch_ID itself is virtual and unsafe on a retired seat.
unsigned long long FootStamp(const FootClass* object);
bool CanBoard(const FootClass* rider, unsigned long long expected = 0);
void RetiringPassenger(const AbstractClass* rider);
void FinishPassengerRemoval(const AbstractClass* rider);

struct PassengerToken {
    const FootClass* object;
    unsigned long long stamp;
    explicit PassengerToken(const FootClass* p) : object(p), stamp(FootStamp(p)) {}
    bool Live() const { return stamp && CanBoard(object, stamp); }
    bool Present() const { return stamp && FootStamp(object) == stamp; }
};
}
