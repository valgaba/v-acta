#include "widgets/frame.h"

Frame::Frame(QWidget *parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("Frame"));
}

Frame::~Frame() = default;
