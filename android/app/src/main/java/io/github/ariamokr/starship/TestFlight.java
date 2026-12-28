package io.github.ariamokr.starship;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.util.LinkedHashMap;
import java.util.Map;

// Lets a PC on the cable start a test: the app flies a level by itself, with nobody in the headset. The PC puts a file
// into the app's folder, a line NAME=value for each switch of the game's test pilots (src/port/CoopTest.c), and opens
// the app. tests/quest_level_test.py does so for every level. Without the file, a start is like any other.
final class TestFlight {
    static final String FILE = "test-flight.txt";
    // What the names of all the switches begin with: the test pilots', and those for a game together over the network
    // (src/port/net/CoopNet.h). Nothing else counts
    private static final String SWITCHES = "STARSHIP_(COOP|NET)[A-Z0-9_]*";

    private TestFlight() {
    }

    // Takes the file out of the folder and returns its switches; none if there is no file. It counts for one start
    // only: if it can't be deleted it doesn't count at all, or every start from then on would be a test
    static Map<String, String> take(File folder) {
        Map<String, String> switches = new LinkedHashMap<>();
        File file = new File(folder, FILE);
        if (!file.isFile()) {
            return switches;
        }
        try (BufferedReader reader = new BufferedReader(new FileReader(file))) {
            String line;
            while ((line = reader.readLine()) != null) {
                int equals = line.indexOf('=');
                if (equals > 0 && line.substring(0, equals).matches(SWITCHES)) {
                    switches.put(line.substring(0, equals), line.substring(equals + 1).trim());
                }
            }
        } catch (IOException e) {
            switches.clear();
        }
        if (!file.delete()) {
            switches.clear();
        }
        return switches;
    }
}
