cmake_minimum_required(VERSION 3.16)
project(LangTrainer VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Sql)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Sql)

add_executable(LangTrainer
    main.cpp
    fluency.cpp
    fluency.h
    customvocab.cpp
    customvocab.h
    addworddialog.cpp
    addworddialog.h
    verbdata.cpp
    verbdata.h
    noundata.cpp
    noundata.h
    russiankeyboard.cpp
    russiankeyboard.h
    germankeyboard.cpp
    germankeyboard.h
    polishkeyboard.cpp
    polishkeyboard.h
    nounformsdialog.cpp
    nounformsdialog.h
    nounexercisedialog.cpp
    nounexercisedialog.h
    pronoundata.cpp
    pronoundata.h
    pronounformsdialog.cpp
    pronounformsdialog.h
    pronounexercisedialog.cpp
    pronounexercisedialog.h
    adjectivedata.cpp
    adjectivedata.h
    adjectiveformsdialog.cpp
    adjectiveformsdialog.h
    adjectivetargetsdialog.cpp
    adjectivetargetsdialog.h
    adjectiveexercisedialog.cpp
    adjectiveexercisedialog.h
    polishadjectivedata.cpp
    polishadjectivedata.h
    polishadjectiveformsdialog.cpp
    polishadjectiveformsdialog.h
    polishoptionsdialog.cpp
    polishoptionsdialog.h
    polishexercisedialog.cpp
    polishexercisedialog.h
    germanprepositionoptionsdialog.cpp
    germanprepositionoptionsdialog.h
    germanprepositionexercisedialog.cpp
    germanprepositionexercisedialog.h
    sentenceconstructiondialog.cpp
    sentenceconstructiondialog.h
    germansentencedata.cpp
    germansentencedata.h
    germansentencegenerator.cpp
    germansentencegenerator.h
    sentenceexercisedialog.cpp
    sentenceexercisedialog.h
    german_sentences.json
    selectiondialog.cpp
    selectiondialog.h
    verbformsdialog.cpp
    verbformsdialog.h
    verbexercisedialog.cpp
    verbexercisedialog.h
    resources.qrc
)
target_link_libraries(LangTrainer PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Sql)
