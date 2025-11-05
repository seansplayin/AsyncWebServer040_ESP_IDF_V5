#include <ESPAsyncWebServer.h>
#include "WebServerManager.h"
#include "FirstWebpage.h"
#include "Config.h"

#define VERSION_INFO " -AsyncWebServer039_IDE2.3.8- "

extern AsyncWebServer server;

const char firstPageHtml[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<link rel="icon" type="image/png" sizes="48x48" href="/favicon.png">
    <title>Solar Control System</title>
    <meta charset="UTF-8">
    <style type="text/css">
        h1{
          color:purple;
          font-size:30px;
          line-height:100%%;
          font-weight:bold;
        }
        h2{
         color:#459;
         font-size:12px;
         line-height:100%%;
         font-weight:bold;
         text-align:center;
         }
         h3{
          color:#459;
          font-size:18px;
          line-height:100%%;
          font-weight:bold;
          text-align:center;
         }
         h4{
          color:purple;
          font-size:11px;
          line-height:100%%;
          font-weight:bold;
          text-align:right;
         }
         h5{
          color:purple;
          font-size:11px;
          line-height:100%%;
          font-weight:bold;
          text-align:center;
         }
         h6{
          color:purple;
          font-size:12px;
          line-height:100%%;
          font-weight:bold;
          text-align:center;
         }
         h7{
          color:#459;
          font-size:11px;
          line-height:50%%;
          font-weight:bold;
          text-align:left;
         }
         h8{
          color:purple;
          font-size:14px;
          line-height:100%%;
          font-weight:bold;
          text-align:center;
         }
         h9{
          color:#000000;
          font-size:14px;
          line-height:100%%;
          
          text-align:left;
         }
         h10{
          color:#000000;
          font-size:14px;
          line-height:100%%;
          
          text-align:right;
         }
        body{
             
            font-family:'Lucida Sans Unicode', 'Lucida Grande', sans-serif, Helvetica;
            font-size:14px;
            line-height:100%%;
            text-align:left;
         }
    .pump {
        display: flex;
        align-items: center;
        margin-bottom: 10px;
        color: purple;
        flex-wrap: nowrap;
        }
    .pump-title {
        flex: 1 1 auto;
        text-align: left;
        margin-left: 10px;
        color: purple;
        white-space: nowrap;
    }
    .pump-mode {
        
        align-items: right;
        justify-content: flex-start;
        padding-right: 20px; /* Adjust as needed flex: 2 2 auto;
        display: flex;*/
        flex-wrap: nowrap;
    }
    .pump-mode label {
        margin-right: 1px;
    }
    .pump-state {
        flex: 0 0 auto;
        text-align: right;
        margin-right: 10px;
        color: purple;
    }
    .pump select {
        margin-left: 5px;
        background-color: white;
        color: blue;
    }
    .pump select:hover {
        background-color: darkblue;
    }
    .pump select:focus {
        outline: 2px solid rgba(0,0,255,0.6);
        outline-offset: 2px;
        }
    .blue-button {
        background-color: white;
        color: blue;
        padding: 0px 4px;
        font-size: 14px;
        cursor: pointer;
        border: 1px solid blue;
        border-radius: 3px;
        }
    .blue-button:hover {
        background-color: darkblue;
    }
    .blue-button:focus {
        outline: 2px solid rgba(0,0,255,0.6);
        outline-offset: 2px;
        }
    .pump-state .on {
    color: blue !important;
    font-weight: bold !important;
    background-color: #e6f3ff !important;
    //padding: 2px 4px;
    border-radius: 3px;
}
    .pump-state .off {
    color: black !important;
    font-weight: normal !important;
    background: none !important;
}

    #heatingCalls p {
    color: purple;
    font-size: 14px;
    }

#heatingCalls span {
    font-weight: normal;
}

#TemperatureValues {
    font-size: 14px;
    color: #000000;
}

.temperature-row {
    display: flex;
    justify-content: space-between;
    line-height: 1.5;
}

.temperature-row .left {
    text-align: left;
    width: 50%;
}

.temperature-row .right {
    text-align: right;
    width: 50%;
}

#InformationBox {
    font-size: 14px;
    color: #000000;
    line-height: 0.5;
     margin: 15px 0;
    justify-content: center;
}

    </style>
</head>
<body>
    <table border="10" cellpadding="4" cellspacing="5" bgcolor="white">
        <tr>
            <td valign="top" align="left" bgcolor="#0e1117">
                <h5>
                    <div>
                        Current time: <span id="currentTime" style="color:blue">--:--</span>
                        &emsp; &emsp; &emsp; &emsp;
                        Date: <span id="currentDate" style="color:blue">--</span>
                    </div>
                    <br><br>
                    <div>
                        Uptime: <span id="uptime" style="color:blue">--</span>
                    </div>
                </h5>
            </td>
            <td align="center" bgcolor="#0e1117">
                <h1>Solar Thermal System</h1>
            </td>
            <td valign="bottom" align="right" bgcolor="#0e1117">
                <h4>
                    <div>
                        Version = <span style="color:blue">%VERSION_INFO%</span>
                    </div>
                    <br><br>
                    <div>
                        Alarm state = <span id="alarmState" style="color:blue">no Alarms</span>
                    </div>
                </h4>
            </td>
        </tr>
        <tr>
            <td valign="top" width="33%%" > 
                <h3>System Temperatures</h3>
                <div>
                    <h2>Outside Temperatures</h2>
                    </div>
                    <div>
                        Outside Ambient (DTemp3Average): <span id="outsideT">--</span>
                        <br>
                        600 Gal Storage (DTemp2Average): <span id="storageT">--</span>
                        <br>
                        Collector Manifold (PT1000Average): <span id="panelT">--</span>
                        <br>
                        Collector Supply (DTemp1Average): <span id="CSupplyT">--</span>
                        <br>
                        Collector Return (DTemp6Average): <span id="CreturnT">--</span>
                        <br>
                        Circ Loop Supply (DTemp4Average): <span id="supplyT">--</span>
                        <br>
                        Circ Loop Return (DTemp5Average): <span id="CircReturnT">--</span>
                        <br>
                                               
                    </div>
                    <h2>Inside Temperatures</h2>
                    <div>
                        DHW Glycol Supply (DTemp7Average): <span id="DhwSupplyT">--</span>
                        <br>
                        DHW Glycol Return (DTemp8Average): <span id="DhwReturnT">--</span>
                        <br>
                        Furance Glycol Loop Supply (DTemp9Average): <span id="HeatingSupplyT">--</span>
                        <br>
                        Furance Glycol Loop Return (DTemp10Average): <span id="HeatingReturnT">--</span>
                        <br>
                        DHW Pot EXCH In (DTemp12Average): <span id="PotHeatXinletT">--</span>
                        <br>
                        DHW Pot EXCH Out (DTemp13Average): <span id="PotHeatXoutletT">--</span>
                        <br>
                        DHW Pot EXCH Out (DTemp11Average): <span id="dhwT">--</span>
                        <br>
                </div>
            </td>
            
        

    <!-- Update your 'Relay Status & Control' section to include the 'pumps' div -->
    <!-- Ensure that the 'pumps' div has an ID of 'pumps' -->
    <td valign="top" width="33%%" >
        <h3>Status/Control: Pumps, Valves, Heat Tape</h3>
        
        <h8><div id="globalControls" style="text-align:center; margin-top:20px;">
    <p>Set All Pumps:  <button id="allAutoButton" class="blue-button">AUTO</button></div></p>
    <div id="globalControls" style="text-align:center;" >
    <p>Set All Pumps:  <button id="allOffButton" class="blue-button">OFF</button></p></div></h8>

        
        <div id="pumps">
            <!-- Pump controls will be generated by JavaScript -->
        </div>
    </td>

     <td valign="top" width="33%%" >
                <h3>Heating Calls</h3>
    <div id="heatingCalls">
        <p>Call for DHW Heating: <span id="dhwHeatingCallStatus">--</span></p>
        <p>Call for Heating: <span id="heatingCallStatus">--</span></p>
    </div>
</td>
        </tr>
        
        <tr>
     
<td valign="top" width="33%" > 
    <div id="TemperatureValues">
        <h3>Temperature Values</h3>

        <!-- PT1000 Temperatures -->
        <div class="temperature-row">
            <span class="left">pt1000Current: <span id="pt1000Current">--</span></span>
            <span class="right">pt1000Average: <span id="pt1000Average">--</span></span>
        </div>

        <!-- DTemp Sensors -->
        <!-- DTemp1 -->
        <div class="temperature-row">
            <span class="left">DTemp1: <span id="DTemp1">--</span></span>
            <span class="right">DTempAverage1: <span id="DTempAverage1">--</span></span>
        </div>

        <!-- DTemp2 -->
        <div class="temperature-row">
            <span class="left">DTemp2: <span id="DTemp2">--</span></span>
            <span class="right">DTempAverage2: <span id="DTempAverage2">--</span></span>
        </div>

        <!-- DTemp3 -->
        <div class="temperature-row">
            <span class="left">DTemp3: <span id="DTemp3">--</span></span>
            <span class="right">DTempAverage3: <span id="DTempAverage3">--</span></span>
        </div>

        <!-- DTemp4 -->
        <div class="temperature-row">
            <span class="left">DTemp4: <span id="DTemp4">--</span></span>
            <span class="right">DTempAverage4: <span id="DTempAverage4">--</span></span>
        </div>

        <!-- DTemp5 -->
        <div class="temperature-row">
            <span class="left">DTemp5: <span id="DTemp5">--</span></span>
            <span class="right">DTempAverage5: <span id="DTempAverage5">--</span></span>
        </div>

        <!-- DTemp6 -->
        <div class="temperature-row">
            <span class="left">DTemp6: <span id="DTemp6">--</span></span>
            <span class="right">DTempAverage6: <span id="DTempAverage6">--</span></span>
        </div>

        <!-- DTemp7 -->
        <div class="temperature-row">
            <span class="left">DTemp7: <span id="DTemp7">--</span></span>
            <span class="right">DTempAverage7: <span id="DTempAverage7">--</span></span>
        </div>

        <!-- DTemp8 -->
        <div class="temperature-row">
            <span class="left">DTemp8: <span id="DTemp8">--</span></span>
            <span class="right">DTempAverage8: <span id="DTempAverage8">--</span></span>
        </div>

        <!-- DTemp9 -->
        <div class="temperature-row">
            <span class="left">DTemp9: <span id="DTemp9">--</span></span>
            <span class="right">DTempAverage9: <span id="DTempAverage9">--</span></span>
        </div>

        <!-- DTemp10 -->
        <div class="temperature-row">
            <span class="left">DTemp10: <span id="DTemp10">--</span></span>
            <span class="right">DTempAverage10: <span id="DTempAverage10">--</span></span>
        </div>

        <!-- DTemp11 -->
        <div class="temperature-row">
            <span class="left">DTemp11: <span id="DTemp11">--</span></span>
            <span class="right">DTempAverage11: <span id="DTempAverage11">--</span></span>
        </div>

        <!-- DTemp12 -->
        <div class="temperature-row">
            <span class="left">DTemp12: <span id="DTemp12">--</span></span>
            <span class="right">DTempAverage12: <span id="DTempAverage12">--</span></span>
        </div>

        <!-- DTemp13 -->
        <div class="temperature-row">
            <span class="left">DTemp13: <span id="DTemp13">--</span></span>
            <span class="right">DTempAverage13: <span id="DTempAverage13">--</span></span>
        </div>
    </div>
</td>


        <td valign="top" width="33%%" >
        <div id="InformationBox">
        
    <h3>System Configuration</h3>
           
    <p>Min Lead Start Temp(PT1000): <span id="panelTminimum">--</span></p>
    <p>Lead On Diff.(PT1000 vs DTemp5): <span id="PanelOnDifferential">--</span></p>
    <p>Lag On Diff.(DTemp6 vs DTemp11): <span id="PanelLowDifferential">--</span></p>
    <p>Lead Off Diff.(PT1000 vs DTemp5): <span id="PanelOffDifferential">--</span></p>
    <br>
    <p>Boiler On Temperature: <span id="Boiler_Circ_On">--</span></p>
    <p>Boiler Off Temperature: <span id="Boiler_Circ_Off">--</span></p>
    <br>
    <p>600 Gallon High Temperature Limit: <span id="StorageHeatingLimit">--</span></p>
    <br>
    <p>Circ Loop On Diff.(DTemp5 vs DTemp6): <span id="Circ_Pump_On">--</span></p>
    <p>Circ Loop Off Diff.(DTemp5 vs DTemp6): <span id="Circ_Pump_Off">--</span></p>
    <br>
    <p>Heat Tape On Temperature: <span id="Heat_Tape_On">--</span></p>
    <p>Heat Tape Off Temperature: <span id="Heat_Tape_Off">--</span></p>
    
</div>
</td>

      <td valign="top" width="33%%" style="background-color:white" align="center">
    <div style="width:408px; height:400px; overflow:hidden; position:relative;">
  <iframe src="/second-page"
    style="width:800px; height:800px; border:none; transform:scale(0.5); transform-origin:0 0; position:absolute; top:0; left:0;">
  </iframe>
</div>

</td>



        
        
    </table>

    <script>
     
    
    document.addEventListener('DOMContentLoaded', function () {
    var ws = new WebSocket('ws://' + window.location.hostname + '/ws');
 
    var pumpStates = Array(9).fill({ state: '--', mode: 'Auto', name: 'Pump' }); // Index 0 unused, 1-8 for pumps

    ws.onopen = function() {
        console.log('WebSocket connection established');
        ws.send('init'); // Request initial data
    };

     // ── every second ask for a fresh uptime ──
       setInterval(function(){
         if (ws.readyState === WebSocket.OPEN) {
      ws.send('getUptime');
      }
      }, 1000);
       
    // Simplify message handling to avoid redundancy
       ws.onmessage = function(event) {
        handleWebSocketMessage(event.data);
    };

// Add event listeners for the buttons
    document.getElementById('allAutoButton').addEventListener('click', function() {
        ws.send('setAllPumps:auto');
    });

    document.getElementById('allOffButton').addEventListener('click', function() {
        ws.send('setAllPumps:off');
    });
    
    function handleWebSocketMessage(data) {
    console.log('Processing data:', data);
    if (data.startsWith('Temperatures:')) {
        var tempData = data.substring('Temperatures:'.length).split(',');
        tempData.forEach(function(item) {
            item = item.trim();
            if (item.length === 0) return;
            var keyValue = item.split(':');
            if (keyValue.length >= 2) {
                var tempName = keyValue[0].trim();
                var tempValue = keyValue.slice(1).join(':').trim();
                var element = document.getElementById(tempName);
                if (element) {
                    if (tempValue === "N/A") {
                        element.textContent = tempValue;
                    } else {
                        element.textContent = tempValue + '°F';
                    }
                    console.log(`Updated ${tempName} to ${tempValue}°F`);
                } else {
                    console.warn('Element with ID ' + tempName + ' not found.');
                }
            } else {
                console.warn('Invalid temperature data:', item);
            }
        });
    } else if (data.startsWith('DateTime:')) {
        var dateTimeData = data.substring('DateTime:'.length).split(',');
        var dateStr = '', timeStr = '';
        dateTimeData.forEach(function(item) {
            var keyValue = item.split(':');
            if (keyValue.length >= 2) {
                var key = keyValue[0].trim();
                var value = keyValue.slice(1).join(':').trim();
                if (key === 'currentTime') {
                    timeStr = value;
                } else if (key === 'currentDate') {
                    dateStr = value;
                }
            } else {
                console.warn('Invalid DateTime data:', item);
            }
        });
        if (timeStr) {
            document.getElementById('currentTime').textContent = timeStr;
        } else {
            console.warn('Time string is empty or undefined');
        }
        if (dateStr) {
            document.getElementById('currentDate').textContent = dateStr;
        } else {
            console.warn('Date string is empty or undefined');
        }
    } else if (data.startsWith('PumpStatus:')) {
        try {
            var pumpStatusData = JSON.parse(data.substring('PumpStatus:'.length));
            console.log('Parsed PumpStatus:', pumpStatusData);
            updatePumpStatuses(pumpStatusData);
        } catch (e) {
            console.error('Error parsing PumpStatus data:', e, 'Raw data:', data);
        }
    } else if (data.includes("State") && data.includes("Mode")) {
        var parts = data.split(',');
        var pumpUpdates = [];
        var pumpIndex = null;
        var state = null;
        var mode = null;
        var name = `Pump`; // Default name
        parts.forEach(function(part) {
            var keyValue = part.split(':');
            if (keyValue.length >= 2) {
                var key = keyValue[0].trim();
                var value = keyValue[1].trim();
                if (key.match(/^pump(\d+)State$/)) {
                    pumpIndex = parseInt(key.match(/^pump(\d+)State$/)[1]);
                    state = value.toLowerCase().trim();
                } else if (key.match(/^pump(\d+)Mode$/)) {
                    pumpIndex = parseInt(key.match(/^pump(\d+)Mode$/)[1]);
                    mode = value.charAt(0).toUpperCase() + value.slice(1);
                }
            }
        });
        if (pumpIndex && (state === 'on' || state === 'off') && mode) {
            pumpStates[pumpIndex] = {
                state: state,
                mode: mode,
                name: pumpStates[pumpIndex]?.name || `Pump ${pumpIndex}`
            };
            console.log(`Cached legacy pump ${pumpIndex}: state=${state}, mode=${mode}`);
            pumpUpdates.push({
                pumpIndex: pumpIndex,
                name: pumpStates[pumpIndex].name,
                state: state,
                mode: mode
            });
            updatePumpStatuses(pumpUpdates);
        } else {
            console.warn('Invalid legacy pump data:', data);
        }
    } else if (data.startsWith('Uptime:')) {
        var uptimeValue = data.substring('Uptime:'.length).trim();
        document.getElementById('uptime').textContent = uptimeValue;
    } else if (data.startsWith('HeatingCalls:')) {
        var heatingCallData = data.substring('HeatingCalls:'.length).split(',');
        heatingCallData.forEach(function(item) {
            var keyValue = item.split(':');
            if (keyValue.length >= 2) {
                var key = keyValue[0].trim();
                var value = keyValue[1].trim();
                var statusElement = null;
                if (key === 'DHW') {
                    statusElement = document.getElementById('dhwHeatingCallStatus');
                } else if (key === 'Heating') {
                    statusElement = document.getElementById('heatingCallStatus');
                }
                if (statusElement) {
                    statusElement.textContent = value;
                    if (value === 'ACTIVE') {
                        statusElement.style.color = 'blue';
                        statusElement.style.fontWeight = 'bold';
                    } else {
                        statusElement.style.color = 'black';
                        statusElement.style.fontWeight = 'normal';
                    }
                }
            } else {
                console.warn('Invalid HeatingCalls data:', item);
            }
        });
    } else if (data.match(/^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}$/)) {
        var dateTimeParts = data.split(' ');
        if (dateTimeParts.length === 2) {
            var dateStr = dateTimeParts[0];
            var timeStr = dateTimeParts[1];
            document.getElementById('currentDate').textContent = dateStr;
            document.getElementById('currentTime').textContent = timeStr;
        } else {
            console.warn('Unexpected date-time format:', data);
        }
    } else if (data.startsWith('Configuration:')) {
        var configData = data.substring('Configuration:'.length).split(',');
        configData.forEach(function(item) {
            item = item.trim();
            if (item.length === 0) return;
            var keyValue = item.split(':');
            if (keyValue.length >= 2) {
                var configName = keyValue[0].trim();
                var configValue = keyValue.slice(1).join(':').trim();
                var element = document.getElementById(configName);
                if (element) {
                    if (configValue === "N/A") {
                        element.textContent = configValue;
                    } else {
                        element.textContent = configValue + '°F';
                    }
                    console.log(`Updated ${configName} to ${configValue}°F`);
                } else {
                    console.warn('Element with ID ' + configName + ' not found.');
                }
            } else {
                console.warn('Invalid configuration data:', item);
            }
        });
    } else {
        console.warn('Unhandled WebSocket message:', data);
    }
}




       // Function to update pump statuses
function updatePumpStatuses(pumpStatusData) {
    // Update pumpStates cache
    pumpStatusData.forEach(function(pump) {
        var pumpIndex = pump.pumpIndex;
        var pumpState = pump.state.toLowerCase().trim();
        var pumpMode = pump.mode.charAt(0).toUpperCase() + pump.mode.slice(1);
        if (pumpState !== 'on' && pumpState !== 'off') {
            console.warn(`Invalid pump state for ${pump.name}: ${pumpState}`);
            pumpState = 'off';
        }
        pumpStates[pumpIndex] = {
            state: pumpState,
            mode: pumpMode,
            name: pump.name
        };
        console.log(`Cached pump ${pumpIndex} (${pump.name}): state=${pumpState}, mode=${pumpMode}`);
    });
    // Rebuild DOM for all pumps
    var pumpsContainer = document.getElementById('pumps');
    pumpsContainer.innerHTML = ''; // Clear existing content
    for (var i = 1; i <= 10; i++) {
        var pump = pumpStates[i] || { state: '--', mode: 'Auto', name: `Pump ${i}` };
        var pumpIndex = i;
        var pumpName = pump.name;
        var pumpState = pump.state;
        var pumpMode = pump.mode;
        var pumpDiv = document.createElement('div');
        pumpDiv.className = 'pump';
        var titleSpan = document.createElement('span');
        titleSpan.className = 'pump-title';
        titleSpan.textContent = pumpName;
        var modeSpan = document.createElement('span');
        modeSpan.className = 'pump-mode';
        var label = document.createElement('label');
        label.setAttribute('for', `pump${pumpIndex}Mode`);
        label.textContent = 'Mode:';
        var select = document.createElement('select');
        select.id = `pump${pumpIndex}Mode`;
        select.onchange = function() {
            changePumpMode(pumpIndex, this.value);
        };
        ['Auto', 'On', 'Off'].forEach(function(optionValue) {
            var option = document.createElement('option');
            option.value = optionValue;
            option.textContent = optionValue;
            if (pumpMode === optionValue) {
                option.selected = true;
            }
            select.appendChild(option);
        });
        modeSpan.appendChild(label);
        modeSpan.appendChild(select);
        var stateSpan = document.createElement('span');
        stateSpan.className = 'pump-state';
        stateSpan.innerHTML =
            `State: <span id="pump${pumpIndex}State" class="${pumpState}">${pumpState}</span>`;
        pumpDiv.appendChild(titleSpan);
        pumpDiv.appendChild(modeSpan);
        pumpDiv.appendChild(stateSpan);
        pumpsContainer.appendChild(pumpDiv);
        console.log(`Updated DOM for pump ${pumpIndex}: state=${pumpState}, class=${pumpState}`);
    }
}




    // Function to send pump mode changes
    function changePumpMode(pumpIndex, mode) {
    console.log(`Changing pump ${pumpIndex} mode to: ${mode}`);
    ws.send(`setPumpMode:${pumpIndex}:${mode.toLowerCase()}`);
}

// Expose the function globally
window.changePumpMode = changePumpMode;



        // Generate pump controls with the desired layout
        function generatePumpControls() {
    var pumpsContainer = document.getElementById('pumps');
    var numPumps = 10; // Match numPumps from Config.h
    for (var i = 1; i <= numPumps; i++) {
        var pumpDiv = document.createElement('div');
        pumpDiv.className = 'pump';
        var titleSpan = document.createElement('span');
        titleSpan.className = 'pump-title';
        titleSpan.textContent = `Pump ${i}`;
        var modeSpan = document.createElement('span');
        modeSpan.className = 'pump-mode';
        modeSpan.innerHTML = `
            Mode:
            <select id="pump${i}Mode" onchange="changePumpMode(${i}, this.value)">
                <option value="Auto">Auto</option>
                <option value="On">On</option>
                <option value="Off">Off</option>
            </select>
        `;
        var stateSpan = document.createElement('span');
        stateSpan.className = 'pump-state';
        stateSpan.innerHTML = `State: <span id="pump${i}State">--</span>`;
        pumpDiv.appendChild(titleSpan);
        pumpDiv.appendChild(modeSpan);
        pumpDiv.appendChild(stateSpan);
        pumpsContainer.appendChild(pumpDiv);
    }
}

        generatePumpControls();
    });
</script>

</body>
</html>
)rawliteral";

String processor(const String& var) {
    if (var == "VERSION_INFO") {
        return VERSION_INFO;
    }
    // Return an empty string for unknown placeholders
    return String();
}


void setupFirstPageRoutes() {
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        request->send_P(200, "text/html; charset=UTF-8", firstPageHtml, processor);
    });
}
