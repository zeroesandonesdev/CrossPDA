# Spec Delta

## Purpose

Defines a simple Palm-style calculator for everyday sums, with memory and a way
to put the result into a note.

## ADDED Requirements

### Requirement: Basic arithmetic
The calculator SHALL add, subtract, multiply, divide, and handle percentages, change of sign and clearing, with finger-sized keys and at least 10 significant digits.

#### Scenario: Kit order
- **WHEN** 12 x 8.50 is entered and = is tapped
- **THEN** the result is 102

#### Scenario: Divide by zero
- **WHEN** 5 / 0 is entered and = is tapped
- **THEN** the display shows an error and the next key press starts a new sum

### Requirement: Memory
The calculator SHALL offer memory add, memory subtract, memory recall and memory clear, and SHALL keep the memory and last result across sleep.

#### Scenario: After sleep
- **GIVEN** 102 is in memory
- **WHEN** the device sleeps and wakes and the calculator is opened
- **THEN** memory recall gives 102

### Requirement: Copy the result into a note
The calculator SHALL offer to copy the current result into a note, either a new note or the end of a chosen existing note.

#### Scenario: Into an existing note
- **WHEN** Copy to note is chosen with result 102 and the note "Kit order" is picked
- **THEN** "102" is appended to "Kit order"
