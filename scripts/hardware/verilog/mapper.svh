// J1 в положении MX, J3 разрешает загрузку регистра A16–A19.
tran(J1[2],J1[1]), (J3[2],J3[3]);
pullup(R1[2]), (R2[2]);
reg [15:0] addr = 0;
reg [3:0] bank = 0;
reg reset_n=1, we_n=1;
assign {XP1[6],XP1[7],XP1[9],XP1[8],XP1[5],XP1[17],XP1[13],XP1[11],
        XP1[10],XP1[12],XP1[14],XP1[16],XP1[15],XP1[18],XP1[20],XP1[19]} = addr;
assign {XP1[27],XP1[25],XP1[23],XP1[21]} = bank;
assign {XP1[56],XP1[42],XP1[37]} = {reset_n,we_n,1'b1};
wire [7:0] u_n = {XP1[44],XP1[47],XP1[48],XP1[49],XP1[50],XP1[51],XP1[52],DD10[2]};
wire [3:0] page = {XP1[32],XP1[30],XP1[31],XP1[29]};

task automatic decode(input [15:0] a);
    addr = a; #60;
    `CHECK(u_n == (a < 16'hffe0 ? 8'hff : ~(8'h80 >> a[4:2])))
endtask

integer i;
initial begin
    #20; reset_n=0; #60; reset_n=1; #60;
    `CHECK(XP1[38] == 1 && page == 0)
    for (i=0; i<32; i=i+1) decode(16'hffe0+i);
    for (i=5; i<16; i=i+1) decode(16'hffff ^ (1<<i));
    for (i=0; i<16; i=i+1) begin
        bank=i; decode(16'hfffe);
        we_n=0; #60; we_n=1; #60;
        `CHECK(page == bank && XP1[38] == 1)
        bank=~bank; decode(16'hfff3);
        we_n=0; #60; we_n=1; #60;
        `CHECK(page == i)
    end
    done();
end
