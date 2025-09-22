# Toy Switch in C
This is a toy project that implements a round robin switch in C. The switch has N ports, where N can be set, each one with a message queue with length 100. It uses a semaphore to lock a queue while accessing it, both for reading and writing, preventing race conditions.

![The program running](https://i.imgur.com/cxCVFMt.gif)
