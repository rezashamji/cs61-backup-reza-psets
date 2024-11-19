Author and collaborators
========================

Primary student
---------------
Reza Shamji

Collaborators
-------------

Andrew Jing helped me understand the importance of using helper functions in this pset - specifically how to linking the BNF grammar intuition to the command::run, pipeline, and conditional functions. He also helped me truly understand the nuances of why we need to use vectors or static castings, the importance of looping through each conditional, pipeline, argument, and operation in specific cases to run the shells' commands, and how it is important to do this in a certain order so that we follow that grammar. He also helped me understand why it is important to use the global variable success to determine when programs should run.

Ricardo Linares helped me understand and figure out how I was not correctly closing up pipe ends with regards to pipelines, as well as helped me undertsand why I should handle part of my pipelines in command::run rather than all in the pipeline helper function. He also helped me understand how it is important to redirect specific pipeline reads and writes before checking redirections.

Lorena Aguilar Nuncio helped me understand how background was simpler than I thought and how I should think about simply forking a child process for the background and using a helper function for background to be called in run_list. 




Citations
---------
I used ChatGPT to help explain the goals of each phase to me and to explain functions we spoke about in class like waitpid and execvp.
https://chatgpt.com/share/673c0aa8-3500-800a-bf55-9c070b314688
