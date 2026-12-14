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

### Requirement: Copy the result
The calculator SHALL offer Copy, which puts the current result on the clipboard (owner, 2026-12-14: in place of Copy to note).

#### Scenario: Pasting a result
- **GIVEN** the result is 102
- **WHEN** Copy is tapped and Paste is chosen in a note being edited
- **THEN** "102" is inserted at the caret

### Requirement: Keys are outlined
Each calculator key SHALL be drawn with an outline.

#### Scenario: Key edges
- **WHEN** the calculator is shown
- **THEN** every key has a visible border
