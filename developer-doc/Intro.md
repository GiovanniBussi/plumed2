\mainpage PLUMED Developer Manual

Use this manual to extend PLUMED, work on its C++ core, or integrate it into a molecular dynamics engine.

\section developer_contribute Contribute to PLUMED

- \ref HowToContributeToPlumed explains the contribution process.
- \ref DeveloperPitfalls collects checks to run when changing an Action or shared code.
- \ref usingDoxygen explains how to document your changes.

PLUMED aims to remain portable. Prefer the C++ standard library and LAPACK. Keep features that require additional libraries opt-in so the default build remains portable.

\section developer_actions Write a PLUMED Action

Start with \ref AddingAColvar or \ref AddingAFunction. Most new Actions can be implemented in a single C++ file. See \ref INHERIT for the base classes and \subpage TOOLBOX for reusable components.

\section developer_api Explore the C++ API

Read \ref ABriefIntroduction for an overview of the core. Use search to find classes and methods, or browse the <a href="inherits.html">graphical class hierarchy</a>. See the <a href="../coverage/index.html">local coverage report</a> if it was generated, or the branch-specific coverage site for CI reports.

\section developer_integrate Integrate PLUMED into an MD engine

- \ref HowToPlumedYourMD covers integration into a molecular dynamics engine.
- \ref Migration211 describes changes for input files written for PLUMED 2.10.

\defgroup TOOLBOX Tool Box
@{
Classes providing basic tools in plumed.

Classes of this group are designed to be reusable and to incorporate all sorts of functionality in plumed.
We try to keep their documentation as complete and clear as possible so as to increase the
chance that they will be reused.

If you implement a new class that you think might be useful to others please add it to the 
list by including the following inside the header file.
\verbatim
\ingroup TOOLBOX
\endverbatim
@}

\defgroup MULTIINHERIT Classes for multiple inheritance
@{
Classes for multiple inheritance.

Each of these classes implements some special feature which can
be then used to compose complex Actions.
All of them are "public virtual" derivatives of PLMD::Action,
so that it is possible to build ad Action which is based on multiple
classes from this group. This is the only place in the Action hierarchy
where multiple inheritance should be used.

Multiple inheritance allows for immediate combination of these features,
but add some C++ subtleties. If you do not fully understand them don't worry
and directly inherits from classes in the \ref INHERIT group.

To add a class to this group, just put a
\verbatim
\ingroup MULTIINHERIT 
\endverbatim
statement somewhere inside the header.
@}

\defgroup INHERIT Base classes for CVs, functions, biases, etc.
@{
Classes which can be used to create CVs, functions, biases and so on.

The typical way to add a new feature to plumed is to create a new class
which just inherits from one of the classes of this group. For example,
a new collective variable can be created by inheriting from PLMD::Colvar.
Most of the \ref INPUTDIRECTIVES are based on classes from this group.

To add a class to this group, just put a
\verbatim
\ingroup INHERIT
\endverbatim
statement somewhere inside the header.
@}

\defgroup INPUTDIRECTIVES Classes providing input directives
@{
Classes which implement directive that we used in the plumed input file.

Most of these classes are only used to provide a new feature which will be
available from the plumed input file. As such, they are typically not reused in
other places of the code. For this reason, almost all of them are directly
provided into an implementation file (.cpp), and have no accociated header file (.h).
A notable exceptions is PLMD::SetupMolInfo, which needs to be accessed directly
from other classes.




Each of these classes provides one directive for the plumed input file.
This list is built automatically based on the PLUMED_REGISTER_ACTION macro.
@}


