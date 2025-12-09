Names: 
   Angelo Maniacci - amm928
   Gabriel Rodriguez - gjr86

Test Plans:
   Use testc and rawc to create concurrent games of Nim between 2 users at a time (no extra credit).

Descriptions:
   testc has overhead that allows for simple inputs
   rawc takes in input of the form 0|xx|<cmd4Bytes>|<field1>|<field2IfApplicable>|

Design Notes:
   Using fork and socket, we created a working Nim game that connects 2 users over TCP in a provided internal server that runs concurrent games until one user wins.