#pragma once

#include <QString>

namespace core {

class ProgressParser {
public:
    struct Update {
        bool hasTime = false;
        double seconds = 0.0;
        bool ended = false;
    };

    Update feedLine(const QString& line);
    void reset();

private:
    double m_lastSeconds = 0.0;
};

} // namespace core
