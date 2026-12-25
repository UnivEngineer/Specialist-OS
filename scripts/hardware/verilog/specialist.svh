// Вместо ВМ80 и счётчика подаём адрес, DBIN и фазы C3:C2.
// DD16 задаёт окно CPU. Сигналы RAS, CAS и WE формирует сама схема.
reg [15:0] addr = 0;
reg [1:0] phase = 0;
reg [7:0] data;
reg dbin = 0, drive = 0, reset_n = 1, pc4 = 0;
assign {DD18[36],DD18[39],DD18[38],DD18[37],DD18[40],DD18[1],DD18[35],DD18[34],
        DD18[33],DD18[32],DD18[31],DD18[30],DD18[29],DD18[27],DD18[26],DD18[25]} = addr;
`define CPU_DATA {DD18[6],DD18[5],DD18[4],DD18[3],DD18[7],DD18[8],DD18[9],DD18[10]}
assign `CPU_DATA = drive ? data : 8'bz;
assign DD18[17] = dbin;
assign {DD2[2],DD2[3]} = phase;
assign {DD16[5],DD16[8],DD16[9],DD45[13]} = {reset_n,2'b01,pc4};
wire [7:0] select_n = {DD45[6],DD29[11],DD27[20],DD26[20],DD25[20],DD24[20],DD23[20],DD22[20]};
wire [7:0] bus = `CPU_DATA;

task automatic cycle(input [15:0] a, input wr, input [7:0] d, output [7:0] result);
    addr = a; drive = wr; data = d; dbin = !wr; #60;
    `CHECK({DD36[4],DD36[15]} == 2'b11)
    phase = 1; #60;
    `CHECK({DD36[4],DD36[15]} == 2'b01)
    phase = 2; #60;
    `CHECK({DD36[4],DD36[15],DD36[3]} == {2'b00,!wr})
    result = bus;
    phase = 3; #60;
    phase = 0; drive = 0; dbin = 0; #60;
    `CHECK(bus === 8'bz)
endtask

integer i;
reg [7:0] value;
reg [15:0] other;
initial begin
    #100;
    // После сброса подмена старших разрядов до снятия First start через PC4.
    pc4 = 1; reset_n = 0; #50; reset_n = 1; #50;
    `CHECK(select_n == 8'hfe)
    pc4 = 0; #50;
    for (i=0; i<32; i=i+1) begin
        addr = i << 11; #50;
        `CHECK(select_n == (i < 24 ? 8'hff : ~(8'b1 << (i-24))))
        `CHECK(DD30[1] == (i >= 24))
    end
    for (i=0; i<8; i=i+1) begin
        cycle(16'h5555,1,1<<i,value);
        cycle(16'h5555,0,0,value);
        `CHECK(value == (1<<i))
    end
    for (i=0; i<16; i=i+1) begin
        other = 16'b1 << i;
        cycle(0,1,8'h00,value);
        cycle(other,1,8'hff,value);
        cycle(other,0,0,value);
        `CHECK(value == 8'hff)
        cycle(0,0,0,value);
        if (value !== 0)
            $fatal(1,"write FF at %04h changes 0000 from 00 to %02h", other,value);
    end
    done();
end
