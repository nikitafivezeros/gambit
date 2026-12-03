QT += core gui quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = gambit_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/book.h ../src/recognize.h ../src/theme.h ../src/translator.h
SOURCES += gambit_tests.cpp ../src/backend.cpp ../src/book.cpp ../src/recognize.cpp ../src/theme.cpp ../src/translator.cpp