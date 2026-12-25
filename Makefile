CXX ?= g++
CXXFLAGS := -std=c++17 -O2 -Wall -Ithird_party/ymfm/src

CORE_SRCS := \
	src/core/ChipEngine.cpp \
	src/core/Ym2612Core.cpp \
	src/core/BuiltinSnesBank.cpp \
	src/io/MidiParser.cpp \
	src/io/Sf2Loader.cpp \
	src/io/GameMusicImporter.cpp \
	src/io/WavWriter.cpp \
	src/ui/PixelCanvas.cpp \
	src/ui/TrackerUI.cpp \
	third_party/ymfm/src/ymfm_opn.cpp \
	third_party/ymfm/src/ymfm_adpcm.cpp \
	third_party/ymfm/src/ymfm_ssg.cpp \
	third_party/ymfm/src/ymfm_misc.cpp

all: chippy_cli

chippy_cli: $(CORE_SRCS) src/cli/main_cli.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

clean:
	rm -f chippy_cli *.wav *.bmp
