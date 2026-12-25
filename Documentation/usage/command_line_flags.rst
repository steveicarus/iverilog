

iverilog Command Line Flags
===========================

The iverilog command is the compiler/driver that takes the Verilog input and
generates the output format, whether the simulation file or synthesis
results. This information is at least summarized in the iverilog man page
distributed in typical installations, but here we try to include more detail.

General
-------

These flags affect the general behavior of the compiler.

* -c <cmdfile>

  This flag selects the command file to use. The command file is an
  alternative to writing a long command line with a lot of file names and
  compiler flags. See the Command File Format page for more information.

* -d <flag>

  Enable compiler debug output. These are aids for debugging Icarus Verilog,
  and this flag is not commonly used.
  The flag is one of these debug classes:

  * scope
  * eval_tree
  * elaborate
  * synth2

* -g <generation flag>
  the generation is the compiler language, and specifies the language and
  extensions to use during the compile. The language level can be selected
  by a major level selector, and by controlling various features. Various
  "-g" flags can be compined. For example, to get Verilog 2001 without
  specify supoprt, use "-g2001 -gno-specify".

  The supported flags are:

  * 1995

    This flag enables the IEEE1364-1995 standard.

  * 2001

    This flag enables the IEEE1364-2001 standard.

  * 2001-noconfig

    This flag enables the IEEE1364-2001 standard with config file support
    disabled. This eliminates the config file keywords from the language and
    so helps some programs written to older 2001 support compile.

  * 2005
    This flag enables the IEEE1364-2005 standard. This is default enabled
    after v0.9.

  * 2009
    This flag enables the IEEE1800-2009 standard, which includes
    SystemVerilog. The SystemVerilog support is not present in v0.9 and
    earlier. It is new to git master as of November 2009. Actual SystemVerilog
    support is ongoing.

  * 2012

    This flag enables the IEEE1800-2012 standard, which includes
    SystemVerilog.

  * 2017

    This flag enables the IEEE1800-2017 standard, which includes
    SystemVerilog.

  * 2023

    This flag enables the IEEE1800-2023 standard, which includes
    SystemVerilog.

  * verilog-ams

    This flag enables Verilog-AMS features that are supported by Icarus
    Verilog. (This is new as of 5 May 2008.)

  * assertions/supported-assertions/no-assertions

    Enable or disable SystemVerilog assertions. When enabled, assertion
    statements are elaborated. When disabled, assertion statements are parsed
    but ignored. The supported-assertions option only enables assertions that
    are currently supported by the compiler.

  * specify/no-specify

    Enable or disable support for specify block timing controls. When
    disabled, specify blocks are parsed but ignored, except that the delayed
    terminals of ``$setuphold`` and ``$recrem`` are still connected to their
    reference and data signals. A constant bit-select delayed terminal is
    connected to just that bit. When enabled, specify blocks cause timing
    path and timing checks to be active.

    The VVP target implements ``$width`` checks on local scalar
    ``posedge`` or ``negedge`` references. Limits and optional thresholds must
    be finite nonnegative constants; parameters and specparams are allowed.
    Values use the declaring module's time unit and precision. A notifier, if
    supplied, must be a local scalar variable. A violation occurs when the
    measured pulse width is strictly above the threshold and below the limit.
    Standard ``$sdf_annotate`` can update the matching WIDTH limit.
    A WIDTH CELLTYPE mismatch is diagnosed but does not itself prevent an
    update; reference/edge matching and limit validation still apply.

    ``$period`` checks accept the same local scalar reference,
    constant limit and optional notifier forms, without a threshold argument.
    They measure successive selected edges of the reference signal. The first
    edge establishes history; each later selected edge compares the previous
    reference time before refreshing it. An interval strictly below the limit
    violates the check; equality is safe. Standard ``$sdf_annotate`` can update
    the matching PERIOD limit independently of WIDTH checks on the same signal.

    A WIDTH or PERIOD reference event can have a scalar HDL qualifier after
    ``&&&``. Supported forms are a local signal, its bitwise complement, or a
    comparison of that signal with ``1'b0`` or ``1'b1`` using ``==``, ``!=``,
    ``===`` or ``!==``. With an X/Z signal, logical comparisons and case
    inequality enable the check. Bare, complemented and case-equality
    qualifiers require a definite matching bit. The condition is sampled at
    each physical reference transition without generating events from condition
    changes. Masked events do not change timing history. WIDTH applies the
    qualifier to both its declared opening edge and its implicit opposite closing
    edge, retaining the opening timestamp after a close. PERIOD compares and
    refreshes history only on qualified selected edges.

    A bare SDF WIDTH/PERIOD event matches every eligible declaration on the
    selected reference and edge. An explicit ``COND`` matches the declared
    local scalar signal or its case equality with ``1'b0`` or ``1'b1``,
    independently of the signal value during annotation. Recompile HDL to
    retain this source identity in VVP. Older records and the other admitted
    HDL qualifier forms participate in wildcard annotation and have no
    ``vpiCondition`` expression handle on the pulse reference terminal.
    Vector and hierarchical HDL references are diagnosed as unsupported. WIDTH also accepts
    unconditional lists equivalent to ``posedge`` or ``negedge``. VVP runs
    these checks and vlog95 emits them. The stub target displays WIDTH for
    debugging. SDF annotation refusals are reported as
    diagnostics and do not necessarily change the process exit code.
    Changing a WIDTH or PERIOD limit through SDF between the two edges
    of a measurement has not been verified.
    General four-state timing-check behavior remains unverified.

    VVP also implements local scalar ``$setup``, ``$hold``, ``$setuphold``,
    ``$recovery``, ``$removal`` and ``$recrem`` checks with finite nonnegative
    limits and optional scalar notifiers.
    Each event in these checks can independently use a local scalar
    ``&&&`` qualifier: a bare signal, ``signal === 1'b0``, or
    ``signal === 1'b1``.

    A ``$setuphold`` data event can also select a constant bit of a local
    one-dimensional packed vector. SDF uses its declared index to select
    the check. The data terminal exposed through VPI identifies that bit.

    In scalar ``$setuphold`` and ``$recrem`` declarations, a delayed terminal
    can be a local scalar net or a constant bit of a one-dimensional packed
    net. Declarations sharing a destination bit must use the same source.
    Nonnegative scalar ``$setuphold`` and ``$recrem`` checks accept separate
    optional timestamp and timecheck conditions. A local scalar or one-bit
    literal equal to 1 enables the corresponding operation. The timestamp
    condition records the event; the timecheck condition compares the event
    with the opposite history. Named delayed terminals continue to drive the
    cell when either condition is false. Other expressions and signed HDL
    limits with optional conditions produce a warning and skip that check.

    A scalar ``$setuphold`` can use a negative HOLD declared in HDL or
    back-annotated from SDF at the start of simulation. When either event
    has an ``&&&`` qualifier, both events must specify a posedge or negedge.
    Each qualifier is sampled on its own event:
    the reference at the original clock and the data at delayed delivery.
    Changes to a qualifier do not cancel the functional data transfer.
    Checks on the same local data source share one delayed-data
    stream in that instance. The reference stays at its original time. VVP
    quantizes the limits to the module precision, then shifts the data by
    the largest negative HOLD magnitude plus one global simulation tick.
    Every enabled participant must admit that shift with positive remaining
    SETUP. Diagnostics measure intervals on the delivered signals.
    Scaled-real VPI reads return the signed HOLD and unsigned tick reads
    return zero for that component.

    When the rounded HOLD is negative and its magnitude is at least SETUP,
    HDL elaboration and SDF annotation report an error and use zero for HOLD.
    A partial SDF entry is checked with the retained value of the other
    component. For example, replacing SETUP in 120/-60 ps with 50 ps
    requests 50/0 ps. A 0/0 check cannot trigger a violation.
    For a signed window, the endpoints are excluded. Its ability to trigger
    depends on the global simulation precision after the limits have been
    rounded at the cell precision. If just one global tick separates the
    endpoints, no event fits strictly inside. VVP currently cannot choose
    an interior tick for the delayed data in that case.

    Apply the signed limits at simulation time zero, before any participating
    check sees a selected reference edge. To change the shift, apply the
    limits before a named delayed-data terminal delivers a non-X value or
    queues a transition. With implicit delayed data, VVP can still deliver one
    time-zero binary initialization at the new shift if its earlier value
    has populated only the internal timing history. For separate SDF
    entries that start from HDL 0/0, apply the
    positive SETUP before the negative HOLD, or supply both in a single
    SETUPHOLD entry. A negative HOLD of at least one tick applied first
    gives a negative window at SETUP zero, so both limits stay at zero.
    When several checks on a shared data signal start with small positive
    limits, set each participating SETUP to a feasible value before writing
    negative HOLDs. Each write uses the other checks' current limits.
    A write that cannot configure
    the shared stream reports a diagnostic and
    preserves that object's previous limits. Other timing roles on the
    raw data source can preclude a shift.

    For static HDL with negative SETUP, unconditional scalar ``$setuphold``
    checks on the same local reference can share a delayed clock. Its delay
    is the largest quantized negative SETUP magnitude plus one global tick.
    Data stays at its original time. For a clock delay *r*, each active
    check must admit the limits ``SETUP + r`` and ``HOLD - r`` with both
    positive. A peer with just one zero limit retains its original event
    ordering. If the checks or other timing roles on that clock preclude
    a shared delay, VVP reports the zero-SETUP approximation and keeps the
    original clock. When the rounded negative SETUP magnitude reaches or
    exceeds HOLD, elaboration retains the zero-SETUP approximation.
    Scaled-real VPI reads preserve the signed SETUP.
    Unsigned tick reads give zero for that component.

    SDF and VPI cannot replace a statically bound negative SETUP. Other
    declarations on the clock can receive nonnegative replacements
    compatible with its delay.

    At the start of simulation, an unconditional scalar ``$setuphold`` can
    also receive a negative SETUP by SDF annotation or scaled-real VPI
    replacement. Both events must specify an edge. The clock must have a
    named delayed terminal, be free of conflicting timing roles and admit
    the same shift for every check that uses it. Apply the limits before
    any clock delivery or queued transition, while the raw clock is X at
    time zero. For example, with a 1 ps global tick, replacing 0/0 with
    -4/236 ps delays the clock by 5 ps and leaves data at its original time.
    When annotating separate limits from 0/0, apply the positive HOLD
    before the negative SETUP. A direct negative SETUP request needs an
    eligible clock even if rounding gives zero. Partial SDF entries must
    preserve the other component exactly. If negative SETUP leaves one
    tick between the endpoints, SDF retains an existing signed pair or
    uses zero for SETUP on an unsigned pair. A rejected change to an
    already shifted clock leaves its limits and queued deliveries in place.

    A scalar asynchronous flip-flop can also use a static HDL
    ``$recrem`` with one negative limit. The supported connection has two
    unconditional ``$setuphold`` checks on opposite data edges of one
    signal, a rising clock shared with the ``$recrem``, and a rising
    asynchronous release. The ``$recrem`` must name both delayed terminals.
    For negative recovery, VVP delays the clock and adds the same shift to
    the delayed data. For negative removal it delays the asynchronous
    control. The functional cell can sample these same delayed terminals.
    The static group must admit strictly positive check windows in the
    delivered coordinates. If another check occupies the clock or the
    asynchronous input, or if no such shift fits, VVP reports the
    zero approximation and preserves the surviving limit.

    For a falling-clock pair of scalar ``$setuphold`` checks and a rising
    asynchronous release, a static negative REMOVAL can instead delay the
    named control alone. The clock, data and SETUPHOLD conditions retain
    their own timing. WIDTH checks sharing the control measure the delivered
    pulse and sample their own conditions at its edges. Clock WIDTH checks
    and standalone ``$recovery`` and ``$removal`` checks can share the original
    clock. Sharing the asynchronous release with either standalone check
    still prevents the shift. Incompatible timing roles retain the zero
    approximation.

    For an unconditional ``$recrem`` in this falling-clock group, a complete
    SDF RECREM can replace nonnegative limits with positive recovery and
    negative removal at simulation time zero. Name both delayed terminals
    and annotate before driving the participating inputs. The rounded
    window must contain an interior simulation tick. Separate RECOVERY and
    REMOVAL records retain their per-record handling.

    At simulation time zero, a rising release and rising clock can
    share a signed RECREM update with two SETUPHOLD checks on opposite
    edges of one data input. Each SETUPHOLD event may have its own scalar
    ``&&&`` qualifier. VVP samples the named signal when that event
    arrives. A qualifier on the original release can therefore differ
    from one on the delayed release. WIDTH and PERIOD checks on
    the clock or release measure the delivered edges. Both edges shift
    equally, so the pulse limits stay the same. Each check samples its
    declared condition at those edges. Name the delayed clock, data and
    release terminals and apply a paired RECREM record before driving
    the inputs. Negative RECOVERY moves clock and data together. Negative
    REMOVAL moves the release. An omitted field keeps its previous value.
    If the window contains no interior simulation tick, the check uses
    zero for each negative limit. SDF reports the approximation. A
    scaled-real VPI read and the next partial update still use the
    requested pair. For example, changing only recovery from 391 to
    47 ps with removal at -47 ps gives an effective pair of 47/0 ps.
    Changing only removal to -40 ps then gives 47/-40 ps.

    An update that would change a pending delivery leaves both limits
    unchanged. A negative VPI request is subject to the startup
    restriction even if it rounds to zero.

    Scaled-real VPI reads of a bound ``$recrem`` return its signed limits.
    Unsigned tick reads return zero for the negative component. On a
    falling clock, SDF keeps an installed signed pair unchanged. A direct
    VPI write can replace a pair installed at startup while the group is
    still idle at time zero. Static signed pairs remain protected. On an
    unsigned object outside the supported topology, SDF reports the zero
    approximation for a negative SETUP, RECOVERY or REMOVAL. Standalone
    checks require nonnegative HDL limits. If a negative SDF limit
    matches a ``$setup``, ``$hold``,
    ``$recovery`` or ``$removal`` check, the annotator reports an SDF error and
    sets the limit to zero. For WIDTH and PERIOD, it reports an SDF error
    and retains the previous limit. An unmatched SDF timing check reports
    an SDF error and annotation continues with the next record.

  * std-include/no-std-include

    Enable or disable the search of a standard installation include directory
    after all other explicit include directories. This standard include
    directory is a convenient place to install standard header files that a
    Verilog program may include.

  * relative-include/no-relative-include

    Enable or disable adding the local files directory to the beginning of the
    include file search path. This allows files to be included relative to the
    current file.

  * xtypes/no-xtypes

    Enable or disable support for extended types. Enabling types allows for
    new types and type syntax that are Icarus Verilog extensions.

  * io-range-error/no-io-range-error

    When enabled the range for a port and any associated net declaration must
    match exactly. When disabled a scalar port is allowed to have a net
    declaration with a range (obsolete usage). A warning message will be
    printed for this combination. All other permutations are still considered
    an error.

  * strict-ca-eval/no-strict-ca-eval

    The standard requires that if any input to a continuous assignment
    expression changes value, the entire expression is re-evaluated. By
    default, parts of the expression that do not depend on the changed input
    value(s) are not re-evaluated. If an expression contains a call to a
    function that doesn't depend solely on its input values or that has side
    effects, the resulting behavior will differ from that required by the
    standard. Enabling strict-ca-eval will force standard compliant behavior
    (with some loss in performance).

  * strict-expr-width/no-strict-expr-width

    Enable or disable strict compliance with the standard rules for
    determining expression bit lengths. When disabled, the RHS of a parameter
    assignment is evaluated as a lossless expression, as is any expression
    containing an unsized constant number, and unsized constant numbers are
    not truncated to integer width.

  * strict-declaration/no-strict-declaration

  * strict-net-var-declaration/no-strict-net-var-declaration

  * strict-parameter-declaration/no-strict-parameter-declaration

    The standards require that nets, variables, and parameters must be
    declared lexically before they are used.  Using -gno-strict-declaration
    will allow using a data object before declaration, with a warning. The
    warning can be suppressed with -Wno-declaration-after-use.  The option
    can be applied for nets and variables and for parameters separately.

  * shared-loop-index/no-shared-loop-index

    Enable or disable the exclusion of for-loop control variables from
    implicit event_expression lists. When enabled, if a for-loop control
    variable (loop index) is only used inside the for-loop statement, the
    compiler will not include it in an implicit event_expression list it
    calculates for that statement or any enclosing statement. This allows the
    same control variable to be used in multiple processes without risk of
    entering an infinite loop caused by each process triggering all other
    processes that use the same variable. For strict compliance with the
    standards, this behaviour should be disabled.

* -i

  Ignore missing modules. Normally it is an error if a module instantiation
  refers to an undefined module. This option causes the compiler to skip over
  that instantiation. It will also stop the compiler returning an error if
  there are no top level modules. This allows the compiler to be used to check
  incomplete designs for errors.

  NOTE: The "-i" flag was added in v11.0.

* -L <path>

  Add the specified directory to the path list used to locate VPI modules. The
  default path includes only the install directory for the system.vpi module,
  but this flag can add other directories. Multiple paths are allowed, and the
  paths will be searched in order.

  NOTE: The "-L" flag was added in v11.0.

* -l <path>

  Add the specified file to the list of source files to be compiled, but mark
  it as a library file. All modules contained within that file will be treated
  as library modules, and only elaborated if they are instantiated by other
  modules in the design.

  NOTE: The "-l" flag is new as of 2 October 2016. It will become available in
  releases and snapshots made after that date.

* -M<mode>=<path>

  Write into the file specified by path a list of files that contribute to the
  compilation of the design.

  If _mode_ is *all* or *prefix*, this includes files that are included by
  include directives and files that are automatically loaded by library
  support as well as the files explicitly specified by the user.

  If _mode_ is *include*, only files that are included by include directives
  are listed.

  If _mode_ is *module*, only files that are specified by the user or that are
  automatically loaded by library support are listed. The output is one file
  name per line, with no leading or trailing space.

  If _mode_ is *prefix*, files that are included by include directives are
  prefixed by "I " and other files are prefixed by "M ".

* -m<module>

  Add this module to the list of VPI modules to be loaded by the
  simulation. Many modules can be specified, and all will be loaded, in the
  order specified. The system module is implicit and always included (and
  loaded last).

  If the specified name includes at least one directory character, it is
  assumed to be prefixed by the path to the module, otherwise the module is
  searched for in the paths specified by preceding -L options, and if not
  found there, in the iverilog base directory.

  NOTE: The "-m" flag was added in v11.0.

* -o <path>

  Specify the output file. The <path> is the name of the file to hold the
  output. The default is "a.out".

* -S

  Activate synthesis. This flag tells the compiler to do what synthesis it can
  do before calling the code generator. This flag is rarely used explicitly,
  and certain code generators will implicitly enable this flag.

* -u

  Treat each source file as a separate compilation unit (as defined in
  SystemVerilog). If compiling for an IEEE1364 generation, this will just
  reset all compiler directives (including macro definitions) before each new
  file is processed.

  NOTE: The "-u" flag was added in v11.0.

* -v

  Be verbose. Print copyright information, progress messages, and some timing
  information about various compilation phases.

  (New in snapshots after 2014-12-16) If the selected target is vvp, the -v
  switch is appended to the shebang line in the compiler output file, so
  directly executing the compiler output file will turn on verbose messages in
  vvp. This extra verbosity can be avoided by using the vvp command to
  indirectly execute the compiler output file.

* -V

  Print the version information. This skips all compilation. Just print the
  version information, including version details for the various components of
  the compiler.

* -R

  Print the runtime paths of the compiler. This can be useful to find, e.g.,
  the include path of vpi_user.h.

* -W<warning class>

  Enable/disable warnings. All the warning types (other then "all") can be
  prefixed with no- to disable that warning.

  * all

    This enables almost all of the available warnings. More specifically, it
    enables these warnings::

      -Wanachronisms
      -Wenum-conditional
      -Wimplicit
      -Wimplicit-dimensions
      -Wdeclaration-after-use
      -Wmacro-replacement
      -Wportbind
      -Wselect-range
      -Wtimescale
      -Wsensitivity-entire-array

  * anachronisms

    This enables warnings for use of features that have been deprecated or
    removed in the selected generation of the Verilog language.

  * enum-conditional

    This enables warnings for a conditional operator whose operands are two
    different values of the same enum type with a 4-state base type, when its
    condition is 4-state and the result is assigned to a variable of that enum
    type. An x or z condition blends the two operands bit by bit (IEEE
    1800-2023 11.4.11), which can give a value that is not in the
    enumeration. The compiler then warns, and the simulation prints a warning
    when the condition of a conditional operator in procedural code is x or z.
    Division, modulus and power are 4-state conditions even for 2-state
    operands, because division by zero and zero to a negative power give x.
    A 2-state condition, or two operands that are the same constant or
    variable, gives no warning. This warning is off by default and is
    enabled by -Wall. A
    conditional operator selecting between values of an enum with a 2-state
    base type always needs a cast when its condition is 4-state.

  * implicit

    This enables warnings for creation of implicit declarations. For example,
    if a scalar wire X is used but not declared in the Verilog source, this
    will print a warning at its first use.

  * implicit-dimensions

    This enables warnings for the case where a port declaration or a var/net
    declaration for the same name is missing dimensions. Normally, Verilog
    allows you to do this (the undecorated declaration gets its dimensions
    form the decorated declaration) but this is no longer common, and some
    other tools (notable Xilix synthesizers) do not handle this correctly.

    This flag is supported in release 10.1 or master branch snapshots after
    2016-02-06.

  * declaration-after-use

    This enables warnings for declarations after use, when those are not
    flagged as errors (enabled by default). Use no-declaration-after-use
    to disable this.

    This flag was added in version 14.0 or later (and is in the master branch
    as of 2026-03-21).

  * macro-redefinition

    This enables warnings when a macro is redefined, even if the macro text
    remains the same.

    NOTE: The "macro-redefinition" flag was added in v11.0.

  * macro-replacement

    This enables warnings when a macro is redefined and the macro text
    changes. Use no-macro-redefinition to disable this,

    NOTE: The "macro-replacement" flag was added in v11.0.

  * portbind

    This enables warnings for ports of module instantiations that are not
    connected properly, but probably should be. Dangling input ports, for
    example, will generate a warning.

  * select-range

    This enables warnings for constant out-of-bound selects. This includes
    partial or fully out-of-bound select as well as a select containing a 'bx
    or 'bz in the index.

  * timescale

    This enables warnings for inconsistent use of the timescale directive. It
    detects if some modules have no timescale, or if modules inherit timescale
    from another file. Both probably mean that timescales are inconsistent,
    and simulation timing can be confusing and dependent on compilation order.

  * infloop

    This enables warnings for always statements that may have runtime infinite
    loops (i.e. has paths with zero or no delay). This class of warnings is
    not included in -Wall and hence does not have a no- variant. A fatal error
    message will always be printed when the compiler can determine that there
    will definitely be an infinite loop (all paths have no or zero delay).

    When you suspect an always statement is producing a runtine infinite loop,
    use this flag to find the always statements that need to have their logic
    verified. it is expected that many of the warnings will be false
    positives, since the code treats the value of all variables and signals as
    indeterninite.

  * sensitivity-entire-vector

    This enables warnings for when a part select with an "always @*" statement
    results in the entire vector being added to the implicit sensitivity
    list. Although this behavior is prescribed by the IEEE standard, it is not
    what might be expected and can have performance implications if the vector
    is large.

  * sensitivity-entire-array

    This enables warnings for when a word select with an "always @*" statement
    results in the entire array being added to the implicit sensitivity
    list. Although this behavior is prescribed by the IEEE standard, it is not
    what might be expected and can have performance implications if the array
    is large.

  * floating-nets

    This enables warnings for nets that are present but have no drivers.

    This flag was added in version 11.0 or later (and is in the master branch
    as of 2015-10-01).

* -y<libdir>

  Append the directory to the library module search path. When the compiler
  finds an undefined module, it looks in these directories for files with the
  right name.

* -Y<suf>

  Appends suf to the list of file extensions that are used to resolve an
  undefined module to a file name. Should be specified before any -y flag. For
  example, this command::

    % iverilog -Y .sv -y sources src.v

  will try to resolve any undefined module m by looking into the directory
  sources and checking if there exist files named m.v or m.sv.


Preprocessor Flags
------------------

These flags control the behavior of the preprocessor. They are similar to
flags for the typical "C" compiler, so C programmers will find them familiar.

* -E

  This flag is special in that it tells the compiler to only run the
  preprocessor. This is useful for example as a way to resolve preprocessing
  for other tools. For example, this command::

    % iverilog -E -ofoo.v -DKEY=10 src1.v src2.v

  runs the preprocessor on the source files src1.v and src2.v and produces the
  single output file foo.v that has all the preprocessing (including header
  includes and ifdefs) processed.

* -D<macro>

  Assign a value to the macro name. The format of this flag is one of::

    -Dkey=value
    -Dkey

  The key is defined to have the given value. If no value is given, then it is
  assumed to be "1". The above examples are the same as these defines in
  Verilog source::

    `define key value
    `define key

* -I<path>

  Append directory <path> to list of directories searched for Verilog include
  files. The -I switch may be used many times to specify several directories
  to search, the directories are searched in the order they appear on the
  command line.

Elaboration Flags
-----------------

These are flags that pass information to the elaboration steps.

* -P<symbol>=<value>

  Define a parameter using the defparam behavior to override a parameter
  values. This can only be used for parameters of root module instances.

* -s <topmodule>

  Specify the top level module to elaborate. Icarus Verilog will by default
  choose modules that are not instantiated in any other modules, but sometimes
  that is not sufficient, or instantiates too many modules. If the user
  specifies one or more root modules with "-s" flags, then they will be used
  as root modules instead.

* -Tmin, -Ttyp, -Tmax

  Select the timings to use. The Verilog language allows many timings to be
  specified as three numbers, min:typical:max, but for simulation you need to
  choose which set to use. The "-Tmin" flag tells the compiler to at
  elaboration time choose "min" times. The default is "-Ttyp".

Target Flags
------------
