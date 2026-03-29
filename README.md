## Fluxer Bot in C Tinkering

Nothing fancy, just trying out to make a basic bot in C that responds to incoming messages. The bot runs fine if let loose for hours on end and so I'm happy with the result of this quick experiment.

I might pick this up again in the future and see how far I could actually push things to make a serious fluxer API library in C (or C++, still undecided). But for now, I leave it up here as an example in case if someone else is curious and want to play around it with.

## Instructions

All you need is `cjson` and `curl` from the package manager of your choice, a C compiler and GNU Make (optional) to build this project.

The bot will require your personal bot token - at this moment, the application expects a `BOT_TOKEN.secret` file in the location from where it is called (e.g. the root folder of this project if you run it with `make run`).
