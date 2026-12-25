reg [8:0] addr;
reg [7:0] value;
reg ras_n=1, cas_n=1, we_n=1;
assign {EDGE[9],EDGE[20],EDGE[12],EDGE[19],EDGE[18],EDGE[17],EDGE[7],EDGE[8],EDGE[10]} = addr;
assign {EDGE[16],EDGE[14],EDGE[15]} = {ras_n,cas_n,we_n};
`define RAM_DATA {EDGE[24],EDGE[23],EDGE[22],EDGE[21],EDGE[6],EDGE[5],EDGE[4],EDGE[3]}
assign `RAM_DATA = we_n ? 8'bz : value;
wire [7:0] bus = `RAM_DATA;

task automatic cycle(input [17:0] a, input wr, input [7:0] d);
    addr = a[17:9]; we_n = !wr; value = d; #15;
    ras_n = 0; #15; addr = a[8:0]; #15; cas_n = 0; #20;
    `CHECK(bus == d)
    cas_n = 1; ras_n = 1; we_n = 1; #15;
    `CHECK(bus === 8'bz)
endtask

integer i;
initial begin
    cycle(0,1,0);
    for (i=0; i<18; i=i+1) cycle(1<<i,1,i+1);
    cycle(0,0,0);
    for (i=0; i<18; i=i+1) cycle(1<<i,0,i+1);
    for (i=0; i<8; i=i+1) begin
        cycle('1,1,1<<i);
        cycle('1,0,1<<i);
    end
    done();
end
