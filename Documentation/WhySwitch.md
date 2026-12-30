
# Why Choose Speedie

## Language respite: Its about the fresh air.

The [README](README.md) file describes many Speedie strengths. But theres another way of looking at Speedie: As a rescue from what is bad about other languages. I honestly do hate so many features in other languages, they are so painful I'd rather not use them.

Speedie's features add up and work together, thats why its so small despite so many features.

A lot of people complain about C++ / Java / Python, etc. But how many spend time to promote something better, or attempt to switch to something without unnecessary downsides. Well... some do, and I'm one of them.

I mean, switching from C++ to python doesn't count. Because you traded speed for ease. Why even complain? Its an endless loop of complaints then. If you complain about something, you should move from something bad to something good. Not from one version of bad to another version of bad. So... Speedie is that '**good**'. Speedie is the good without the bad.

I'm going to assume you _**already**_ believe the opinions below (at least one!). If not, then just close this file 🤣. I'm not trying to convert anyone.

So pick a dislike or hate:

* You are fed up with [XML and JSON](#xml)
* Your cross-platform QT notepad app [bloats to 90MB and is sluggish](#cross).
* You feel constrained and your intelligence insulted by your language, [you want to grow](#better)
* You find Java slow, bloated, verbose, and limited. _[(But speedie looks nice)](LanguageGuide.md)_
* Your scripting lang is slow as ass
* Your scripting lang became undebuggable over your huge code base
* Your C++ code is a nightmare to look at, and without major effort is crashy as hell
* Your Rust code is [painful to write](Comparisons.md). You switch back to C++ / Java, but lose the pointer safety features
* In your soul, you feel there **must** be something [better than exceptions or multiple returns one of which is an error](Errors.md)
* You are disgusted by LLVM's bloat, you refuse to install LLVM just to use a language
* You can't stand your [IDE's bloat / bugs / slowness](Perry.md). (Xcode, VSCode, IntelliJ, etc) and hate their setup.
* You [refuse to install 10MB](#msg) of "message passing" libraries just to get one program talking to another
* You find GDB [annoying as hell to use](Cake.md)
* You want to learn [assembly but find x86 ugly](#asm), and assemblers as a whole difficult
* You hate learning [CMake, CMakeMake, etc.](#make)
* You don't want to learn Emacs / Vim but **do** want to edit files from the command-line. _(Use `perry file.txt` from the commandline. Perry is a light and fast plain-text-editor, written in Speedie)_

Speedie literally solves **all** of these.

For more reading on slowness issues, look at my [speed test](Speed.md). _(Speedie was faster than C++, and Goose too.)_ For safety/crashing issues, look at my _[safety features](Safety.md)_.


## More Rare Replacements

Jeebox lets you replace more things too, not just XML/JSON.

* You need a custom binary format, you find ProtocolBuffers super bloated and confusing, and know that RIFF-like formats are bad. And you want your data to have both a binary version for speed, AND a textual version (for debug). [Use jbin](jbin.md)!
* You want to avoid DTDs / Schemas because they do not fully validate, and are awkward to read and write, and its just another language you need to learn and remember. [Use jeebox](Jeebox.md)! and just... validate it with a speedie script. You can write very small compact validation code, near to the size of a DTD. And it will run faster. I have [some examples](../Examples/xml_dtd/) showing how to replace XML with Speedie.




## Future dislikes

These rely on features that aren't made yet, but will be added to speedie.

* You hate how complex and wierd Entity Component Systems are. You just want to work with the OOP you are used to, but without making a class hierarchy mess
* You hate OpenGL, due to its overcomplexity, CPU overhead, technical and artistic limitations



## XML / JSON failings

<a name="xml"></a>Try Jeebox. This is an extensible data format. Jeebox is built into Speedie. And you can use jeebox outside of Speedie with libJeebox (a 190KB shared library written in C, auto-transpiled from the exact same source-code. Guaranteed to parse the same way.) Theres a [full comparison against XML/JSON here](xml.md).

Note that the XML-DTD is not extensible, but the Speedie version is extensible. That means, people adding more element-names in future versions, those elements won't be ignored by the DTD, but reject the entire file. So DTD kind of defeats the purpose of XML. Speedie doesn't suffer that.



## Cross platform without the bloat of QT

<a name="cross"></a>You might be upset with QT-Project for its giant compiles. For example the Lazarus IDE (written in QT) compiles to about 37MB or more. Perry written in Speedie, compiles to under 1MB still. If Perry had all the features of Lazarus, it would only grow maybe 10%.

I'm seeing reports of a developer whose note-editing QT app, with animations, compiled to 89MB and he believed this was "small". (For contrast: All of Windows95 installed was about 100MB.)

Building giant executables is slow for you too. Speedie will not do that to you.

_"The cross platform" claim comes with a qualifier that Speedie isn't fully tested on Linux / Windows yet._ But Speedie certainly doesn't have the bloat. And someone has to do the testing to make it good on all platforms, so why not contribute?

### A Strong Basis for Cross-Platform

All of Speedie's libs, rest on standard Unix functions, and SDL2.  The non-speedie code in the compiler is just cross-platform C. The only MacOS / Windows / Linux specific code is to bridge platform differences, like `pthread_setname_np` having one param on MacOSX but two on Linux. _(Why? isnt that just a standard unix call??)_

Most importantly, Speedie has it's own GUI framework, making your programs look and behave exactly the same on all platforms.

So its built on a strong basis.

However to be sure of "true cross platform", you will need to contribute. Test your build on all platforms, then submit any patches needed. I think thats a lot easier than trying to hope a giant slow-moving corporation, will fix your bug in time somewhere within their super-giant code-base.



## Speedie helps you become a better coder

<a name="better"></a>Many languages either force you to be bad, or do not allow your coding strengths to be fully realised. If you hate that, Speedie could be for you.

It has many features that allow writing good code, such as:

* The nil-checker _(Both strict yet friendly and easy going.)_
* Inbuilt vector-types _(Avoid writing `int x, int y, int z` instead of just `|ivec3| P`)_
* A great error-handling system _(Avoid the mess of C++ exceptions or Go error returns)_
* Minimal but intuitive syntax _(C++ is cluttered, Rust even worse, modern basics are very bulky and awkward. Python encourages minimal but very cryptic code.)_
* No garbage variables _(like in C++)_
* The most obvious and shortest code is usually the fastest too, or not far off. _(Unlike scripting langs and slow langs, where simple things like appending lots of strings is slow and tricky.)_

Speedie tries to encourage you into good habits. Such as using a `render` function, to turn an object or datatype into a string. `Render` functions wrap your rendering code in a very clever way, so that it provides two ways of being called.

    printline "Hello here is your report: " + Report.Render + "\n\nI I hope you liked it."

    || fs = faststring()
    fs <~ "Hello here is your report: "
    Report.Render(fs)
    fs <~ "\n\nI I hope you liked it."
    printline fs

Here, "render" was called in two ways. One accepted a buffer, and the other returned a string. This saves you from writing your string functions twice.

A lot of Speedie string functions are written as render functions, but I decided why should I be the only one to benefit from the superior way of doing things. So I bestowed that benefit on you, too. Like this:

    class myclass
        |date| Time
        render // comes with default "|faststring| fs" var
            fs <~ "hello, the time is "
            fs.AppendDate(.time)

Now myclass.render can either return "hello, the time is...", or append it into another faststring buffer. Depending on how it is called.



## Message Passing Bloat

<a name="msg"></a>So... there are libraries like ZeroMQ, that compile to around 4MB stripped, and you'll probably get to statically include 3MB of it.

Speedie has message-passing built in, via its miniscule library PicoMsg (which I also wrote). Probably adds 20KB to your program.

I wasn't going to add one tiny feature (message passing) that was already larger than my entire compiler with its 1000s of features.

Either way... its all built in and "just works". Try one of the message-passing examples to see it working. Perry uses message-passing all the time to communicate with Speedie and Cake.


## Learning Assembly

<a name="asm"></a>Perry has this really nice feature, of an "inbuilt godbolt.org". So thats like the (very cool) [godbolt.org](http://godbolt.org) except built into the IDE, and accessable from one key-stroke. (⌘6). This way, you can tweak your code to get the ASM size down if you like. Or just learn how it is doing things. It even tracks the current instruction while stepping through code in the debugger.

Speedie also has ASM-intrinsic-functions, that compile down to one instruction, which is nice. Like this:

    datatype int64
        operator max (|int64| d, |int64|)
            asm iclm(dest, p1, p2, p1, 0)
            // dest = the register receiving the output
            // p1 = the reg of the first input (implicit self variable)
            // p2 = reg of second input ('d' in this case)
            
            if d > self
                return d
            return self

So you can already write assembly via intrinsics, if you want. You can literally just write any new function you like, then add any Cake-instruction you like via the `asm` keyword.

_(In the future I can expose a feature that lets you write asm directly, without needing intrinsics. This feature already exists but is internal to Speedie.)_

The assembly runs on CakeVM, so its not ARM or x86. But it still functions as a learning exercise. The instruction list is in the file "[vm.box](../Speedie.scproj/speedie.input/ASMBuilder/vm.box)".

CakeVM much like the rest of Speedie, is incredibly well-written. Its a breath of fresh air in the land of ASM.

All the read instructions start with `R`. All the write instructions start with `W`. Bit instructions with `B`. Jump instructions with `J`. etc etc. All nicely organised. I also made the names as cute or funny as possible. `BAND`, `BANK`, `BANG`, `ALLO`, `BFLG` (beefleg), `JMPI` (jumpy), `FEET`, `GRAB`, etc.

Although most names are quite reasonable, like `RD1U`, sensible and predictable. (Reads 1 unsigned byte.)

CakeVM lacks all the legacy cruft of older systems. It compiles to 1/2 of the size of ARM ASM, so you feel like you are coding in a modern system, that if implemented in hardware would probably run 2x faster than an ARM CPU.


## Building In Speedie Is Easy

<a name="make"></a>So, in Speedie, to build you run `spd myproj` from the terminal. Or build in Perry, with ⌘B. Or ⌘R to run. (^B / ^R on linux).

You can build project folders, without needing to specify each source code. Its all auto-discovered. Not all subfolders are read, only the `myproj/myproj.input` subfolder are read from. So that gives you both flexibility and control.

No build tool is needed for simple projects. For more advanced projects that need installation of various files all over, you can actually write your build-script in speedie. Look at [post_install.spd](../Terminal/post_install.spd) for an example. This could be used if you are releasing an open-sourced Speedie project. The users will have speedie anyhow.