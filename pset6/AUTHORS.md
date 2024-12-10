Author and collaborators
========================

Primary student
---------------
Reza Shamji

Collaborators
-------------
Ricardo Linares supported me in understanding the importance of using a file regions mutex for the file locking functions and a separate file operations mutex for locking other functions, to include a filesize variable in the struct, as well as the use of a dirty atomic variable rather than a non-atomic boolean.
In addition, I initially had a hard coded region size and helper function to calculate the file region index based off this, however, he helped me understand the importance of making this size dynamic based off of the file size and number of regions.


Citations
---------
https://chatgpt.com/share/67576eb7-db8c-800a-92fa-3cbcbfd9772e

I used ChatGPT to ask to explain the overall goals of the pset, and also to explain the functions from the hints given for phase 2.
I also asked about why we should follow the Phase 1 instructions to use a recursive mutex, rather than the try_lock, lock, and unlock functions provided in the hints.
Also, after learning about the region locks as a way to implement finer-grained locking from the problem set instructions, I wanted to understand more about this tactic and why it is helpful so I asked about region locks.
I also asked about help with general understanding of when locking and unlocking is best with threads because I wanted to understand this part of synchronization deeper. 