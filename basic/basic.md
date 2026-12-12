# BASIC Processing Mode

## Introduction

The Home Controller supports a variant of the BASIC language that includes extensions to support controlling household devices. Various Shelly, Govee, Tesla and Ecowitt products are supported. 

In keeping with tradition, here is an example script that will output the text “Hello World” on the screen.

10 PRINT “Hello World”
20 END

## Basic Language

BASIC is a simple interpreted language. The language is designed to be easily understood and used by people with little software expertise. It uses common English words, with the result that scripts may be read as structured English.

Each line of a BASIC script has the format:

\[line number \| label:\] statement \<RETURN\>

Notice that line numbers and labels are optional. A statement is composed of one or more of the keywords listed in Table 1 combined with expressions and variable references. The operators that may be used in expressions (and the assignment statement) are listed in Table 2.

|         |        |           |        |
|---------|--------|-----------|--------|
| PRINT   | INPUT  | IF        | THEN   |
| FOR     | NEXT   | TO        | GOTO   |
| GOSUB   | RETURN | EOL       | SYSTEM |
| END     | GET    | GETNEXT   | SET    |
| REM     | QUIET  | CONTEXTID | TARGET |
| VERBOSE | TFTP   | LOG       | DELAY  |
| HOME    | ON     | DUMP      | SHARED |
| COMMON  | RUN    | STOP      |        |

Table 1. BASIC Keywords

### BASIC Variables

BASIC supports three types of variable, floating point variables, integer variables and string variables. In order to simplify scripts, for the non-software engineer, variables do not need to be declared. An alphanumeric string uniquely identifies each variable. Integer variables must have a % suffix. String variable names must have a \$ suffix. BASIC is not a strongly typed language. You may assign integers to strings (a type conversion will take place automatically).

**Variables:-**
Floats (- to +)
Integers (-2,147,483,648 to +2,147,483,647)
Strings (1500 bytes long)

Variable arrays are supported in Home Controller BASIC. An array must be declared using a DIM statement before the array is accessed. The elements of an array are accessed by placing the element number in parentheses immediately after the variable name. For example, myArray(5) could be used to access the sixth element in an array of floating point variables called myArray. Multi-dimensional arrays are supported. A comma separates each index value when accessing a multi-dimensional array. For example, a three dimensional array of integers named multiArray could be accessed using this syntax multiArray%(32,5,86). Array index values are always zero based in Home Controller BASIC.

**IMPORTANT NOTE:-**

Not all variables are available for general use! Some variables are reserved. These variables have a special use related to the Home Controller protocol. Attempting to use these variables may result in confusing behaviour. Consult Section 6.3.1 for a list of the reserved variable names.

### Expressions

An expression is a combination of constants, variables and functions with operators. Expressions are evaluated by the interpreter and used to produce a string or numeric value. Operators perform mathematical or logical operations on values. All of the BASIC operators are listed in Table 2.

|                      |              |
|----------------------|--------------|
| Assignment           | =            |
| Addition             | \+           |
| Subtraction          | \-           |
| Multiplication       | \*           |
| Division             | /            |
| Bitshift Left        | \<\<         |
| Bitshift Right       | \>\>         |
| Bitwise AND          | &            |
| Bitwise OR           | \|           |
| Bitwise NOT          | ~            |
| Exponent             | ^            |
| Comparison           | = \<\> \< \> |
| String Concatenation | ; +          |

Table 2. BASIC Operators

When evaluating a numeric expression, a strict order of precedence is applied to the operators to determine the order in which operators are applied. The order of precedence is defined in Table 3, with the operations listed in the order that they will be performed unless brackets are used to explicitly define the evaluation order.

|                             |              |
|-----------------------------|--------------|
| Brackets                    | ()           |
| Unary Operators             | \- + ~       |
| Exponent                    | ^            |
| Multiplication and Division | \* /         |
| Addition and Subtraction    | \+ -         |
| Bitwise Logic               | & \|         |
| Bitshifts                   | \>\> \<\<    |
| Relational Operators        | = \< \> \<\> |

Table 3. Operator Precedence for numeric expressions

BASIC expressions may contain the math functions listed in Table 4. All math functions accept a single numeric argument and return a numeric value. All angles are in radians. Since many of these functions may work with fractional numbers all values passed to and returned from these math functions are multiplied by 10000 when using integer variable. This means that (for example) the integer value 31416 may be used to represent π.

|      |                    |
|------|--------------------|
| ACOS | Arccosine          |
| ASIN | Arcsine            |
| ATAN | Arctangent         |
| COS  | Cosine             |
| COSH | Hyperbolic Cosine  |
| LN   | Natural logarithm  |
| SIN  | Sine               |
| SINH | Hyperbolic Sine    |
| SQRT | Square Root        |
| TAN  | Tangent            |
| TANH | Hyperbolic Tangent |

Table 4. Math Functions

Some example BASIC expressions are displayed in Table 4. Notice that the + operator may be used to perform string concatenation as well as the usual addition operation. In a mixed expression that contains both numeric and string terms the + operator always means addition. To perform string concatenation in a mixed expression use the ; operator.

|                                  |
|----------------------------------|
| A\$+B\$                          |
| Apple+Two+E                      |
| J+K                              |
| Konstant \* (Jacobian + 50)      |
| Name\$ + “Turkey”                |
| Man\$; “Goat”; “Number”; FileNum |
| P/2 + R\*T - E                   |
| 31416\*Radius^2/10000            |
| SIN(G)/6                         |

Table 4. Example Expressions

### Assignment

Assigning a value to a variable is one of the most fundamental operations in the BASIC language. In BASIC assignment was originally performed with the LET statement. However, in almost every version of BASIC the use of the keyword LET is optional. Assignment is performed using the = operator. A single variable name must appear on the left of the = operator and any valid expression may appear on the right of the = operator.

**Assignment Examples:-**
```
LET J = 10
J = 10
K = J + 50
N\$ = “Jacob”
M\$ = “Too Too”
P\$ = N\$ + “ “ + M\$ + “ and the Hooded Fang”
```
### User Defined Functions

User defined functions may be created with FUNCTION statement. A function is a subroutine that accepts zero or more arguments, executes within its own scope and returns a single value. Function calls may be used within any string or numeric expression. When a function is called within an expression the value returned by the function is used to evaluate the expression. A function is called by using the name of the function followed immediately by a comma separated list of arguments in parentheses.

**Function Call Examples:-**
```
myFunction()
A = sum(B,C)
PRINT “Adding “;B;” and “;C;” we get the sum “;sum(B,C)
IF A \> someFunction(X) THEN PRINT “Test failed”
```
### Control Flow

Execution of a BASIC script begins at the first line of a script and continues executing each line in sequence until an END statement is encountered or the end of the file is reached. The GOTO and GOSUB statements may alter the execution flow. These statements cause execution to jump to a new line in the file. A line number or a label identifies the new line.

The execution order may also be changed by calling or by calling a user-defined function. When a function is called the script suspends at its current position and a new context is created to execute the function. When the function returns its context is destroyed and the calling script continues execution from the instruction immediately after the function call.

Execution flow within certain statements may not be sequential. FOR NEXT, WHILE WEND and IF THEN ELSE statements may cause script execution to either loop or branch.

### BASIC Statements

This section contains a summary of the standard BASIC statements supported by Home Controller BASIC scripts.


**ATOI**

**Syntax** ATOI *string-variable integer-variable*

**Parameters** *string-variable* = name of a string variable containing a decimal number

*integer-variable* = name of an integer variable to hold the result of the conversion

**Description** Converts the text in the *string-variable* to an integer value and stores the result in *interger-variable*. The text is assumed to specify a decimal number. This operation is automatically performed if a string is assigned to an integer variable.

**Example** REM \*\*\*ATOI Example\*\*\*

> P\$ = “42”
>
> ATOI P\$ J


**ATOIHEX**

**Syntax** ATOIHEX *string-variable integer-variable*

**Parameters** *string-variable* = name of a string variable containing a hexadecimal number

*integer-variable* = name of an integer variable to hold the result of the conversion

**Description** Converts the text in the *string-variable* to an integer value and stores the result in *interger-variable*.

**Example** REM \*\*\*ATOIHEX Example\*\*\*

> P\$ = “\$F5C2”
>
> ATOIHEX P\$ J


**BEEP**

**Syntax** BEEP(*frequency*, *duration*)

**Parameters** *frequency* = name of a string variable, integer variable or an expression

*duration* = name of a string variable, integer variable or an expression

**Description** Makes a sound. The frequency is in Hertz and the duration is in milliseconds. Under Windows 95 the frequency and duration are ignored, instead the default sound is output.

**Example** BEEP(800, 1000)


**CHR\$**

**Syntax** CHR\$(*character*)

**Parameters** *character* = ASCII character code

**Description** Use this to create unprintable or difficult to manipulate string characters.

**Example** A\$ = CHR\$(34) + "Some text inside quotes" + CHR\$(34)

PRINT A\$

This example will print the following text on the screen:

> "Some text inside quotes"


**CLOSE**

**Syntax** CLOSE *filenumber*

**Parameters** *filenumber* = name of a integer variable or literal numeric value

**Description** Closes a file previously opened for I/O with the OPEN statement. The *filenumber* is a number from 1 to 10 that was specified when the file was opened.

**Example** CLOSE 1

**COLOUR**

**Syntax** COLOUR(*colour*)

**Parameters** *colour* = name of a integer variable or literal numeric value (in decimal!)

> FOREGROUND_BLUE 0x0001 // text colour contains blue.
>
> FOREGROUND_GREEN 0x0002 // text colour contains green.
>
> FOREGROUND_RED 0x0004 // text colour contains red.
>
> FOREGROUND_INTENSITY 0x0008 // text colour is intensified.
>
> BACKGROUND_BLUE 0x0010 // background colour contains blue.
>
> BACKGROUND_GREEN 0x0020 // background colour contains green.
>
> BACKGROUND_RED 0x0040 // background colour contains red.
>
> BACKGROUND_INTENSITY 0x0080 // background colour is intensified.

**Description** Sets the foreground and background colour of text printed in the Home Controller main console window. The colour is defined by an integer value that may be calculated by summing a suitable combination of the constants defined above.

**Example** COLOUR(7) REM Set the text colour to intense red

**COMMON**

**Syntax** COMMON *variable-list*

**Parameters** *variable-list* = list of variable names separated by commas

**Description** Declares variables that are to be passed to BASIC scripts that are executed with the RUN statement. The COMMON statement may contain forward declarations \[that is, variables that have not been assigned a value may be declared\]. If a variable listed in a common statement has not been assigned a value prior to RUN then that variable will not be passed to the sub-program.

**Example** COMMON Goat, Monkey\$, Kiwi\$, Toad

**DIM**

**Syntax** DIM *variable-list*

**Parameters** *variable-list* = list of variable names separated by commas

**Description** Define the dimensions of one or more array variables. The dimensions of an array variable must be defined before the array is accessed. The dimensions of an array cannot be altered once the array is defined. If a DIM statement is encountered that contains the name of a variable that has already been assigned dimensions then an error is reported. For this reason it is usual to place DIM statements at the top of the script as this helps to avoid accidentally executing a DIM statement twice.

**Example** DIM A(10), B%(20,40), C\$(100)

**DUMP**

**Syntax** DUMP

**Parameters** *none*

**Description** Prints out a summary containing all variable values.

**Example** DUMP

**END**

**Syntax** END

**Parameters** *none*

**Description** END of script. Terminates script file execution.

**Example** REM \*\*\*END Example\*\*\*

PRINT “This text is printed”

END

PRINT “This text is not printed”

**GOSUB … RETURN**

**Syntax** GOSUB {*label* \| *line-number*}

RETURN

**Parameters** *label* = label of the first line of the sub-routine

*line-number* = line number of the first line of the sub-routine

**Description** Pushes the current execution location on the stack and begins execution at the specified line. When a RETURN statement is encountered the previous execution location is pulled off the stack and execution continues from the point after the last GOSUB statement. GOSUB calls may be nested to a depth of 32 sub-routines.

**Example** REM \*\*\*GOSUB Example\*\*\*

> P\$ = “Bananas”
>
> GOSUB Monkey

END

Monkey:

PRINT “Monkeys like “;P\$

RETURN


**GOTO**

**Syntax** GOTO {*label* \| *line-number*}

**Parameters** *label* = label of the first line of the sub-routine

*line-number* = line number of the fist line of the sub-routine

**Description** Jumps to the specified line and resumes execution.

**Example** REM \*\*\*GOTO Example\*\*\*

> InfiniteLoop:

PRINT X

> X = X + 1

GOTO InfiniteLoop

> END

**FOR … NEXT**

**Syntax** FOR *variable* = *x* TO *y* \[STEP *z*\]

NEXT

**Parameters** *variable* = name of an integer variable to be used as a loop counter

*x* = initial value of loop counter

> *y* = final value of loop counter - z
>
> *z* = amount that loop counter is incremented each loop

**Description** Causes the statements between FOR and NEXT to be executed repeatedly until the loop variable exceeds the value *y*. Each time execution reaches the NEXT statement the loop counter is incremented by step size z. z defaults to 1 if not specified. If x is less than or equal to y then execution branches back to the first statement following the FOR.

**Example** REM \*\*\*FOR Example\*\*\*

> FOR X = 1 to 10 STEP 2
> PRINT X
> NEXT
> END

**FUNCTION**

**Syntax** FUNCTION *label(parameter-list)*

**Parameters** *label* = label used to reference the function

*parameter-list* = comma separated list of parameters to be passed to the function

**Description** Defines a function. The subroutine following the FUNCTION statement may be executed by placing the function label in an expression followed by a list of arguments. Prior to executing the sub-routine the arguments are loaded into the variables named in the parameter list. The function is executed in its own scope. This means that variable values that are altered within the function have no affect on the rest of the script.

**Example** REM \*\*\*FUNCTION Example\*\*\*

> PRINT A;” plus “;B;” equals “;sum(A,B)
> END
> FUNCTION sum(A,B)
> Answer = A + B
> RETURN(Answer)

**IF … THEN … ELSE**

**Syntax** IF *expression* THEN ***statement-1*** \[ELSE ***statement-2***\]

> IF *expression* THEN ***block*** \[ELSEIF *expression* THEN ***block***\] \[ELSE ***block***\] END IF

**Parameters** *expression* = any valid comparison (\>, \<, =, \<\>)

**Description** If the expression is true then statement-1 is executed. If the expression is not true then the optional statement-2 is executed if it is present. Finally execution continues at the next statement following the IF THEN ELSE (unless statement-1 or statement-2 causes a branch to occur). When using the block format an END IF statement must be used to terminate the IF statement. Multiple ELSE IF clauses may be used and nesting of IF statements is allowed.

**Example** REM \*\*\*IF THEN ELSE Example\*\*\*
```
IF P \> Q THEN
PRINT “P is greater than Q”
ELSEIF P \< Q THEN
PRINT “P is less than Q”
ELSE
PRINT “P is equal to Q”
END IF
```
**INKEY\$**

**Syntax** *variable* = INKEY\$

**Parameters** *variable* = variable to hold the last keystroke

**Description** This function returns the last key pressed by the user or NULL string if no key has been pressed since the last time INKEY\$ was read.

**Example** REM \*\*\*INKEY\$ Example\*\*\*

> Loop:

Key\$ = INKEY\$

IF Key\$ \<\> “” THEN PRINT “You pressed “;Key\$

GOTO Loop

**INPUT**

**Syntax** INPUT \[*prompt*\] *variable*

**Parameters** *prompt* = text to prompt the user with, in quotes

*variable* = variable to hold the value entered by the user

**Description** Prompts the user to enter a value and stores the value in the *variable*. Either integer or string values may be used.

**Example** REM \*\*\*INPUT Example\*\*\*

> Question:
> INPUT “What is the answer to life, the universe and everything?”,Z\$
> IF Z\$ = “42” THEN
> PRINT “Correct, Mickey”
> ELSE
> GOTO Question
> END

**INPUT#**

**Syntax** INPUT# *file-number*, *variable-list*

**Parameters** *file-number* = name of a integer variable or literal numeric value

> *variable-list* = list of variables to fill with results

**Description** Reads variable values from a text file. Each value in the text file should be delimited with either white space or a comma. Strings in quotation marks are not supported (therefore white space in strings is not supported). The string “EOF” or integer zero will be returned if an attempt is made to read past the end of a file.

**Example** REM \*\*\*INPUT Example\*\*\*

> OPEN input_hash.txt FOR INPUT AS 1
> PRINT “Name”, “Score”
> T = 0
> ReadFile:
> INPUT# 1, N\$, S
> IF N\$ = “EOF” THEN GOTO CloseFile
> PRINT N\$, S
> T = T + S
> GOTO ReadFile
> CloseFile:
> PRINT “TOTAL”, T
> CLOSE 1
> END

**ITOAHEX**

**Syntax** ITOAHEX *integer-variable string-variable*

**Parameters** *integer-variable* = name of an integer variable to hold the result of the conversion

> *string-variable* = name of a string variable containing a hexadecimal number

**Description** Converts the *interger-variable* into a string and stores the result in *string-variable.*

**Example** REM \*\*\*ITOAHEX Example\*\*\*

> J = 63
> ITOAHEX J P\$

**LEFT\$**

**Syntax** LEFT\$ *source destination numchars*

**Parameters** *source* = name of a string variable to extract text from

*destination* = name of a string variable to hold the result

> *numchars* = the number of characters to copy

**Description** Extracts a portion of a string variable *source*. Up to *numchars* characters are copied from the left side of the *source* string to the *destination* string.

**Example** REM \*\*\*LEFT\$ Example\*\*\*

> P\$ = “Superman and Louis Lane”
> LEFT\$ P\$ M\$ 8
> IF M\$ = “Superman” THEN PRINT “LEFT\$ TEST OK”

**Command** LEN

**Syntax** LEN *source destination start end*

**Parameters** *source* = name of a string variable to extract text from

*length* = name of an integer variable to hold the string length result

**Description** Finds the length of string source and stores the length in variable length.

**Example** REM \*\*\*LEN Example\*\*\*

> P\$ = “supercalifradulisticexpaledotious”
> LEN P\$ Length

IF Length \> 25 THEN PRINT “Wow, that’s a long word!”

**MID\$**

**Syntax** MID\$ *source destination start end*

**Parameters** *source* = name of a string variable to extract text from

*destination* = name of a string variable to hold the result

> *start* = index of the first character in the source string to copy
>
> *end* = index of the last character in the source string to copy

**Description** Extracts a portion of a string variable. The *start* and *end* parameters define the bounds of the string text that is to be extracted from the *source* string. The extracted text is place in the *destination* string variable.

**Example** REM \*\*\*MID\$ Example\*\*\*

> P\$ = “Superman and Louis Lane”
> MID\$ P\$ M\$ 5 7
> IF M\$ = “man” THEN PRINT “MID\$ TEST OK”

**ON..GOSUB**
**ON..GOTO**

**Syntax** ON *expression* GOSUB *label-list*

> ON *expression* GOTOT *label-list*

**Parameters** *expression* = valid integer expression with a value in the range 1 to 100

> *label-list* = a list of line labels or line numbers

**Description** Conditional branch statement. The expression is evaluated and the program control branches to the label that corresponds to the value of the expression. If the expression value is *n* then the program branches to the *nth* label in the list.

**Example** REM \*\*\*ON Example\*\*\*

> INPUT “Enter planet number: “, Option

ON Option GOTO Mercury, Venus, Earth, Mars, Uranus, Jupiter

OPEN<span class="indexref" entry="OPEN"></span>

**OPEN**

**Syntax** OPEN *file-name* \[FOR *mode*\] AS *file-number*

**Parameters** *file-name* = name of a string variable or literal string

> *mode* = OUTPUT, INPUT or APPEND
>
> *file-number* = name of a integer variable or literal numeric value

**Description** Opens a file for I/O operations. The *file-name* is the name of the file to either create or open. The mode determines the type of I/O operation. The INPUT mode is used for reading text from a file with the \#INPUT command. The OUTPUT mode and APPEND mode are used to write text to a file. APPEND mode differs from output mode in that new data is written to the end of the file, whereas output mode will overwrite the existing file. If the mode is omitted then OUTPUT mode is assumed. The *file-number* is a unique number from 1 to 10 that is used as a “handle” to the open file in all other file I/O operations. Once a file is open it is always was referenced by its handle, rather than by its file name.

**Example** REM \*\*\*OPEN Example\*\*\*

> OPEN MickyMouse.txt FOR INPUT AS 1
> OPEN Goofy.txt FOR OUTPUT AS 2
> OPEN Pluto.txt AS 3

**PRINT**

**Syntax** PRINT \[*expression-list*\]

**Parameters** *expression-list* = any list of valid expressions

**Description** Outputs text to the screen. If no expression list is provided then a blank line is printed. The position of each printed item is determined by the punctuation used to separate the items in the list. In the list of expressions a comma causes the next item to be printed at the next TAB-STOP, a semi-colon or + causes the next item to be printed immediately adjacent to the last value.

> **Example** REM \*\*\*PRINT Example\*\*\*
>
> P\$ = "Pigling Bland"
> G = 3
> R = 5
> PRINT P\$ + "No Show"
> PRINT
> PRINT "Score Card"
> PRINT
> PRINT "Mr McGregor","Peter Rabit"
> PRINT G," ",R
> PRINT G\*100/(G+R);"%% ",R\*100/(G+R);"%%"
> PRINT
> PRINT "End";
> PRINT "of Score Card"
> END

PRINT#<span class="indexref" entry="PRINT#"></span>

**PRINT#**

**Syntax** PRINT *file-number*, \[*expression-list*\]

**Parameters** *file-number* = name of a integer variable or literal numeric value

> *expression-list* = any list of valid expressions

**Description** Outputs text to a file. The file must previously have been opened in either OUTPUT mode or APPEND mode. The *file-number* is a unique handle to the file that is assigned when the file is opened. If no expression list is provided then a blank line is printed. The position of each printed item is determined by the punctuation used to separate the items in the list. In the list of expressions a comma causes the next item to be printed at the next TAB-STOP, a semi-colon or + causes the next item to be printed immediately adjacent to the last value.

**Example** REM \*\*\*PRINT# Example\*\*\*

> OPEN print_hash.txt FOR OUTPUT AS 1
> PRINT# 1, “Hello World”
> PRINT# 1, "Shame","On you"
> PRINT# 1, G," ",R
> PRINT# 1, G\*100/(G+R);"%% ",R\*100/(G+R);"%%"
> PRINT# 1
> PRINT# 1, "Just a little";
> PRINT# 1, "RESPECT"
> CLOSE 1
> END

**REM**

**Syntax** REM \[*comment*\]

**Parameters** *comment* = text for human readers of the script

**Description** REM is short for “Reminder”. All text after a REM statement up to the end of the line is ignored by the interpreter. REM statements are intended for script file authors to add comments that may help human readers of a script to understand the script.

**Example** REM The variable Z contains the mass of green cheese in orbit

RIGHT\$<span class="indexref" entry="RIGHT$"></span>

**RIGHT\$**

**Syntax** RIGHT\$ *source destination numchars*

**Parameters** *source* = name of a string variable to extract text from

*destination* = name of a string variable to hold the result

> *numchars* = the number of characters to copy

**Description** Extracts a portion of a string variable *source*. Up to *numchars* characters are copied from the right side of the *source* string to the *destination* string.

**Example** REM \*\*\*RIGHT\$ Example\*\*\*

> P\$ = “Superman and Louis Lane”
> RIGHT\$ P\$ M\$ 4
> IF M\$ = “Lane” THEN PRINT “RIGHT\$ TEST OK”

**RUN**

**Syntax** RUN *filename \[argument1\] \[argument2\] \[argument3\] \[argument4\] \[argument5\]*

**Description** Execute another script file. BASIC script files may use the RUN command to nest scripts up to a maximum depth of 10 script files. Variables may be passed to and returned from BASIC scripts using the COMMON and SHARED statements. Up to five arguments may be passed to a script with the run command. The arguments are accessed in the called script via the string variables arg1\$, arg2\$, arg3\$, arg4\$ and arg5\$.

**Examples** Run bean.bas

**HOME**

**Syntax** HOME

**Parameters** *none*

**Description** Moves the cursor back to the start of the current line (far left). Note that this behaviour is slightly different from conventional BASIC. In conventional BASIC the HOME statement returns the cursor to the TOP-LEFT corner of the screen.

**Example** REM \*\*\*HOME Example\*\*\*
```
InfiniteLoop:
HOME
PRINT X
X = X + 1
GOTO InfiniteLoop
END
```

**SHARED**

**Syntax** SHARED *variable-list*

**Parameters** *variable-list* = list of variable names separated by commas

**Description** Declares variables that are to be returned to the parent script when the current script exits. The SHARED statement may contain forward declarations \[that is, variables that have not been assigned a value may be declared\]. If a variable listed in a SHARED statement has not been assigned a value prior to the script exiting then a warning message will be printed and that variable will not be returned to the parent script. If there is no parent script (e.g. the script was RUN from the command line) then the SHARED statement has no effect.

**Example** SHARED Goat, Monkey\$, Kiwi\$, Toad

**STOP**

**Syntax** STOP

**Parameters** *none*

**Description** Suspends the execution of a script and enters BASIC DEBUG Mode. In debug mode you may press F10 to step through the script one command at a time. To resume normal execution press F5. In BASIC DEBUG mode pressing D will display the current value of all variables.

**Example** STOP

**SYSTEM**

**Syntax** SYSTEM(*command*)

**Parameters** *command* = a string to be passed to the system command interpreter (or shell)

**Description** Executes a command as if it was typed at the shell prompt.

**Example** REM \*\*\*SYSTEM Example\*\*\*

SYSTEM(“EvilVirus.exe /nomercy”)

> END

**UCASE\$**

**Syntax** UCASE\$ *source destination*

**Parameters** *source* = name of a string variable to extract text from

*destination* = name of a string variable to hold the result

**Description** Copies the string variable *source* to the string variable *destination* and converts all lower case characters to upper case in the process.

**Example** REM \*\*\*UCASE\$ Example\*\*\*

> IN\$ = “Superman and Louis Lane”
> UCASE\$ IN\$ OUT\$
> IF OUT\$ = “SUPERMAN AND LOUIS LANE” THEN PRINT “UCASE\$ TEST OK”

**WHILE … WEND**

**Syntax** WHILE *expression*

WEND

**Parameters** *expression* = relational expression

**Description** The statements between WHILE and WEND are executed repeatedly until the expression is not true. If the expression is false the first time that the WHILE statement is encountered then the commands between WHILE and WEND are bypassed immediately.

**Example** REM \*\*\*WHILE Example\*\*\*

> X = 0
> WHILE X \< 10
> PRINT X
> X = X + 1
> WEND
> END

## Home Controller Extensions to BASIC

This section describes the non-standard features of Home Controller BASIC language that are provided in order to support the Home Controller protocol, automated testing and other miscellaneous functions.

### Home Controller BASIC Reserved Variables

A number of reserved variables are used to store the results of Home Controller requests. These variables are automatically updated whenever an Home Controller request is transmitted to the target. Attempting to use these variables for general purposes, such as loop counting, may lead to confusing results.

**Reserved Variables:-**
```
Address\$ = IP address of the PC
ContextID\$ = Context ID of the target agent
Date\$ = Current Date
ErrorStatus = Error Status
Instance\$ = last instance received
OctetString\$ = last OCTET STRING received
OctetStringSize = length of last OCTET STRING received
OID\$ = last OID received (name only)
ReturnValue = last value returned by a function
ReturnValue% = last value returned by a function
ReturnValue \$ = last value returned by a function
Target\$ = IP address of the agent (the "target")
Terminal\$ = text received in terminal emulation mode
Time\$ = Current Time
Value = last value received (as an integer)
Value\$ = last value received (as a string)
Version\$ = the Home Controller software version
```
### Home Controller BASIC Functions

This section contains a summary of the non-standard functions added to BASIC to support the Home Controller.

**Delay**

**Syntax** DELAY(*time*)

**Parameters** *time* = string variable or literal string or integer variable

**Description** Stop Home Controller processing for the specified time (tenths of seconds). This command is useful for adding time delays to scripts.

**Examples** DELAY(50)

DELAY(X\$)


**Get**

**Syntax** GET(*object* \[, *instance*\])

**Parameters** *object* = string variable or literal string containing either an OID alias or an OID in dotted decimal notation

*instance* = integer variable, string variable or literal string

**Description** Gets the specified Home Controller object. This command will request *object* from the target. An *instance* need not be provided for scalar objects (instance zero will be requested automatically).

**Examples** GET(resetCount, 0)

GET(activeSwVersion)

GET(1.3.6.1.4.1.2203.1.2.3.4, 25)

GET(pedHsc, J)

**GRAPH**

**Syntax** GRAPH(*port \[*, *title*, {BAR \| XY \| Y}, *window_x*, *window_y*, *window_width*, *window_height*, *min_x*, *min_y*, *max_x*, *max_y\]*)

**Parameters** *port* = unique UDP port used to communicate with graph window

> *title* = name of the graph window

*window_x, window_y* = position of graph window in pixels

> *window_width, window_height* = size of graph window in pixels
>
> *min_x*, *min_y =* minimum values of axes
>
> *max_x*, *max_y =* maximum values of axes

**Description** Creates a graph window for the display of a single graph. The graph window may be closed by calling the graph function with the port number and no other arguments. On many systems the user must choose a number greater than 1024 as the UDP port.

**Example** REM \*\*\*GRAPH Example\*\*\*

> GRAPH(5000, “Constellation”, XY,
>
> 0, 0, 200, 120,
>
> -128, -128, 127, 127)


**Log**

**Syntax** LOG(\[*file-name*\]*)*

**Parameters** *file-name =* string variable or literal string

**Description** Control logging of Home Controller transactions to a file. If no file name is provided then the default file name is used. The default file name is the name of the last log file specified on the command line or Home Controller.LOG if no logs have previously been generated.

**Examples** LOG(myfile.log)

> LOG()

**PLOT**

**Syntax** PLOT(*port*, *x*, *y*)

**Parameters** *port* = unique UDP port used to communicate with graph window

> *x = x* co-ordinate of the point to plot, index of bar to plot, or offset from last point
>
> *y =* y co-ordinates of the point to plot

**Description** Plots a point or draws the bar on the graph.

**Example** REM \*\*PLOT Example\*\*\*

> GRAPH(5000, “Constellation”, XY,
>
> 0, 0, 200, 120,
>
> -128, -128, 127, 127)
>
> FOR X = -128 TO 127
>
> Y = X\*X
>
> PLOT(5000, X, Y)
>
> NEXT

**Retry**

**Syntax** RETRY(*numRetries*)

**Parameters** *numRetries* = a number, integer variable, string variable or literal value

**Description** Specifies the maximum number of automatic retransmissions to be made when an Home Controller request timesout. Note that if retries are enabled then the total time allowed for an Home Controller response is the number of retires multiplied by the timeout plus one additional timeout period.

**Example** RETRY(3)


**Set**

**Syntax** SET(*object,* *instance,* *value*)

**Parameters** *object* = string variable or literal string containing either an OID alias or an OID in dotted decimal notation

*instance* = integer variable, string variable or literal string

> *value* = integer variable, string variable or literal string

**Description** Sets the Home Controller object to the given value. This command will set *object* with instance *instance* to the value given by *value*. The object must be one listed in the MIBs so that the Home Controller knows how to handle the format of *value*.

**Example** SET(resetCommand, 0, 1)

> SET(tftpManager, 4, 192.168.3.4)
>
> SET(ethMacAddress, 0, \$10.\$83.\$12.\$AD.\$51.\$00)

**TFTP**

**Syntax** TFTP

**Description** Execute the TFTP server. When using the “Built In” protocol stack this command will activate the TFTP server and the server will run until one file transfer has been attempted. When using the operating system provided TCP/IP stack (”WinSock”) a TFTP server is automatically launched and running in the background at all times in interactive mode. However, when running a script directly from the shell by passing a file name on the command line (batch mode) the TFTP server is not automatically launched. The TFTP command must be used to launch the TFTP server when operating in batch mode.

**TimeOut**

**Syntax** TimeOut(*milliseconds*)

**Parameters** *milliseconds* = integer variable, string variable or literal value

**Description** Specifies the length of time to wait for a response to an Home Controller request. This command will configure the timeout to *milliseconds* milliseconds in length. Note that if retries are enabled then the total time allowed for an Home Controller response is the number of retires multiplied by the timeout plus one additional timeout period.

**Example** TIMEOUT(10000)

**TimeStamp**

**Syntax** TimeStamp

**Parameters** none

**Description** By default time stamps are placed on all Home Controller responses in the log file. This command may be used to toggle time stamps ON and OFF.

**Example** TIMESTAMP

**Verbose, V**

**Syntax** VERBOSE

**Description** Toggles the detailed display of Home Controller packets between ON and OFF states.

**Example** VERBOSE

**Quiet**

**Syntax** QUIET

**Description** Toggles the display of Home Controller responses between ON and OFF states. With QUIET mode enabled, screen output is only generated by PRINT statements, INPUT statements and some types of error. While debugging a script it is often useful to see the results of each Home Controller request printed out. However, once a script is perfected it is normally preferable to hide the details of individual Home Controller transactions and use PRINT statements to output only the information that users are interested in seeing.

**Example** QUIET



## Basic Debugging

> BASIC is a simple interpreted language, which is suitable for creating automations. Even simple scripts may contain bugs. To assist the user to track down bugs in BASIC scripts a debugging mode has been incorporated into the tool.
>
> The debugging mode allows the user to step through a BASIC script one command at a time as it executes. The user may inspect the value of BASIC variables at any time.
>
> **The BASIC Debug key controls are:**
>
> **D** Dump will display the value of all BASIC variables and then step once
>
> **F5** Continue will continue normal execution until the next STOP or the END of the script
>
> **F10** Step will execute the next command and then STOP
>
> **ESC** Terminate will end the script
>
> There are two main techniques for debugging scripts. The first is to execute the script in trace mode from the Home Controller command line by using the ***trace*** command. This allows the user to step through the script beginning at the first line.
>
> However, sometimes a bug may occur only after a script has executed many lines. To debug these problems a break point may be added by using the **STOP** command. Breakpoints may be made conditional by using an **IF** statement that only executes the **STOP** command when the condition of interest occurs (for example a loop counter exceeds a certain threshold).
>
> The Trace window is illustrated below during a debug session. The next command that will be executed is highlighted with reverse video (“BEEP” is highlighted in the example below).
>


