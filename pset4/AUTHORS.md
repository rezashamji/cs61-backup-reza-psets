Author and collaborators
========================

Primary student
---------------
Reza Shamji

Collaborators
-------------
After implementing partial writes within my read function, Ricardo Linares helped me understand why and how to implement partial writes within the flush function. He also helped me shift my initial io61_readc and io61_writec functions which included calls to my io61_read and io61_write respectively to a more efficient way for byte-by-byte reads. In addition, he supported my understanding in implementing aligned seeks.

Citations
---------
After going through the lseek C++ manual, I asked ChatGPT to explain a bit more about the goal of seek. I also was confused on when user's would use flush and fill on edge cases as well as how memcopy works. In addition, I asked ChatGPT why a byte-by-byte function to read a byte of data would be more optimal than using a function that can read blocks of data to read one byte given my io61_readc and io61_writec functions which included calls to my io61_read and io61_write were not optimized.

https://chatgpt.com/share/6723ec8f-ab94-8002-8c24-4603a7144709