reg [7:0] a, high_byte;
reg [4:0] bank;
reg rd_n, wr_n, stb;
assign {XP1[26],XP1[28],XP1[30],XP1[32],XP1[34],XP1[33],XP1[31],XP1[29]} = a;
assign {XP1[22],XP1[27],XP1[25],XP1[24],XP1[23]} = bank;
assign {XP1[19],XP1[20],XP1[21]} = {rd_n,wr_n,stb};
`define FLASH_ADDR(d) {d[1],d[30],d[2],d[3],d[29],d[28],d[4],d[25],d[23],d[26],d[27],d[5],d[6],d[7],d[8],d[9],d[10],d[11],d[12]}
`define FLASH_RW(d) {d[24],d[31]}
integer i;
initial begin
    for (i=0; i<256; i=i+1) begin
        {rd_n,wr_n} = i[1:0]; bank = i[6:2];
        high_byte = i; a = high_byte; stb = 1; #15;
        stb = 0; #10; a = ~high_byte; #15;
        `CHECK(`FLASH_ADDR(DD1) == {bank[2:0],high_byte,a})
        `CHECK(`FLASH_ADDR(DD2) == `FLASH_ADDR(DD1))
        `CHECK(`FLASH_ADDR(DD3) == `FLASH_ADDR(DD1))
        `CHECK(`FLASH_ADDR(DD4) == `FLASH_ADDR(DD1))
        `CHECK({DD4[22],DD3[22],DD2[22],DD1[22]} == ~(4'b1 << bank[4:3]))
        `CHECK(`FLASH_RW(DD1) == {rd_n | !wr_n,wr_n | !rd_n})
        `CHECK(`FLASH_RW(DD2) == `FLASH_RW(DD1))
        `CHECK(`FLASH_RW(DD3) == `FLASH_RW(DD1))
        `CHECK(`FLASH_RW(DD4) == `FLASH_RW(DD1))
    end
    done();
end
