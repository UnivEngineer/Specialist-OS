// Нумерация XP2 идёт навстречу выводам 21–40 процессора.
reg [15:0] addr;
reg sync=0, dbin=0, wr_n=1, hlda=0, reset=0, phi1=0;
reg tx=0, rx=0;
reg [7:0] value;
assign {DD1[36],DD1[39],DD1[38],DD1[37],DD1[40],DD1[1],DD1[35],DD1[34],
        DD1[33],DD1[32],DD1[31],DD1[30],DD1[29],DD1[27],DD1[26],DD1[25]} = addr;
wire [15:0] external_addr = {XP2[5],XP2[2],XP2[3],XP2[4],XP2[1],XP1[1],XP2[6],XP2[7],
                            XP2[8],XP2[9],XP2[10],XP2[11],XP2[12],XP2[14],XP2[15],XP2[16]};
assign {DD1[19],DD1[17],DD1[18],DD1[21],XP1[12],XP2[19]} = {sync,dbin,wr_n,hlda,reset,phi1};
`define DATA(chip) {chip[6],chip[5],chip[4],chip[3],chip[7],chip[8],chip[9],chip[10]}
assign `DATA(DD1) = tx ? value : 8'bz;
assign `DATA(XP1) = rx ? value : 8'bz;
wire [7:0] cpu = `DATA(DD1);
wire [7:0] ext = `DATA(XP1);
pullup(R1[1]);
`ifdef BA86
pullup(R2[1]);
// Установленные RN1–RN3 задают единицы при отпускании линий ЦП.
// rtran ослабляет сигнал от общего вывода, сопротивление и ёмкость не моделируются.
for (genvar pin=2; pin<=9; pin=pin+1) begin : bias
    rtran (RN1[pin], RN1[1]), (RN2[pin], RN2[1]), (RN3[pin], RN3[1]);
end
`endif
`ifdef BK28
pullup(R2[1]);
tran(R3[1],R3[2]);  // Идеальный вход делителя F1.
`endif

integer i;
reg sending;
initial begin
    // У 74245 DBIN сбрасывает защёлку, SYNC устанавливает её до чтения.
    dbin = 1; sending = 0;
    for (i=0; i<16; i=i+1) begin
        addr = 1 << i; #30;
        `CHECK(external_addr == addr)
    end
    for (i=0; i<64; i=i+1) begin
        {sync,dbin,wr_n,hlda,reset,phi1} = i[5:0]; #40;
        `CHECK({XP1[19],XP1[17],XP1[18],XP2[20],DD1[12],DD1[22]} == i[5:0])
`ifdef BK28
        `CHECK(DD4[1] == ~(reset | (sync & phi1)))
        `CHECK({DD4[2],DD4[3],DD4[4],DD4[22]} == {hlda,wr_n,dbin,reset})
`elsif BA86
        `CHECK({DD4[11],DD4[9]} == {dbin,1'b0})
        `CHECK({DD2[11],DD3[11],DD2[9],DD3[9]} == 4'b1100)
`else
        if (dbin) sending = 0;
        else if (sync) sending = 1;
        `CHECK(DD4[1] == sending)
        `CHECK(DD4[19] == (reset | hlda | !(sending | dbin)))
`endif
    end
    reset=0; hlda=0; phi1=0;
`ifdef BA86
    for (i=0; i<256; i=i+1) begin
        value = i[7:0]; addr = {value, ~value};
`else
    for (i=0; i<8; i=i+1) begin
        value = 1 << i;
`endif
        sync=1; dbin=0; wr_n=1; tx=1; #40;
`ifdef BK28
        `CHECK({DD4[8],DD4[21],DD4[19],DD4[6],DD4[10],DD4[12],DD4[17],DD4[15]} == value)
        tx=0; rx=1; #40;
        `CHECK({DD4[7],DD4[20],DD4[18],DD4[5],DD4[9],DD4[11],DD4[16],DD4[13]} == value)
        rx=0;
`elsif BA86
        `CHECK(external_addr == addr)
        `CHECK(ext == value)
        sync=0; wr_n=0; #40;
        `CHECK(ext == value)
        wr_n=1; tx=0; dbin=1; rx=1; #40;
        `CHECK(cpu == value)
        // HLDA может появиться ещё до завершения чтения в T3.
        hlda=1; #40;
        `CHECK(cpu == value)
        dbin=0; rx=0; addr=16'bz; #40;
        `CHECK(external_addr === 16'hffff && ext === 8'hff)
        hlda=0;
`else
        `CHECK(ext == value)
        sync=0; wr_n=0; #40;
        `CHECK(ext == value)
        hlda=1; #40;
        `CHECK(ext === 8'bz)
        hlda=0; wr_n=1; tx=0; dbin=1; rx=1; #40;
        `CHECK(cpu == value)
        reset=1; #40;
        `CHECK(cpu === 8'bz)
        reset=0; rx=0;
`endif
    end
    done();
end
